// @pvz-online: M3 Go 中继服务器 —— 房间与分发。
// 房间 = 一张席位表（1..6 号位 → 连接）。房主（建房者）随时可能坐在任意席位
// （换过位的话），"房主走了"按连接认，不按席位认——但房主坐哪一席由 hostSeat
// 持久记着（房主掉线进保留期时 bySeat 上没有指针，只靠指针找会错位）。
// 掉线的席位进"保留"（holds）：保留期内名字+构建对得上的人可以 REJOIN 坐回来，
// 过期没回来才广播离开（清扫见 sweepOnce）。
// 并发模型：所有房间/席位状态改动都在 s.mu 下做；socket 写一律走连接的写队列，
// 绝不在这里直接写 socket。
package main

import (
	"math/rand"
	"pvzrelay/internal/releasewire"
	"strings"
	"sync"
	"sync/atomic"
	"time"
)

// seatHold 一个掉线席位的保留：谁（名字+构建）在什么时候之前可以坐回来。
type seatHold struct {
	flow          bool
	credential    [16]byte
	name          [nameSize]byte
	build         uint16
	until         time.Time
	watchIdentity uint32
	seatObserver  bool
}

type Room struct {
	matchPreset     uint8
	matchMode       uint8
	matchCreated    time.Time
	matchSeats      [maxPlayers + 1]matchReservation
	sharedBuild     uint16
	sharedStart     []byte
	sharedEndless   []byte
	sharedPaused    bool
	viewerRequestID uint32
	watchIdentity   uint32
	watchOrder      []uint8
	observer        [watchRouteMax + 1]*observerSubscription
	viewers         [watchRoomLimit]roomViewer
	viewerHolds     [watchRoomLimit]seatHold
	flow            roundFlow
	finale          finaleHealth
	public          bool
	started         bool
	gateManaged     bool
	joinOpen        bool
	gateRequest     uint32
	gateEpoch       uint32
	roundWaitMask   uint8
	code            string
	host            *Conn
	hostSeat        uint8 // 房主坐哪一席（建房 = 1；换位跟着换；房主重连时重绑）
	bySeat          [maxPlayers + 1]*Conn
	// 席位保留：非体面断开的席位在这儿挂着，等本人 REJOIN 回来。
	// until 零值 = 没保留。hostSeat 的保留过期 = 房主不会回来了，散房。
	holds [maxPlayers + 1]seatHold
}

// roster 按席位升序列名册（含房主在内的所有上座席位）。调用方持 s.mu。
func (r *Room) roster() []rosterEntry {
	out := make([]rosterEntry, 0, maxPlayers)
	for i := 1; i <= maxPlayers; i++ {
		if c := r.bySeat[i]; c != nil && !c.seatObserver {
			out = append(out, rosterEntry{seat: uint8(i), build: c.build, name: c.name})
		}
	}
	return out
}

// holdActive 这个席位的保留还没过期？调用方持 s.mu。
func (r *Room) holdActive(seat uint8, now time.Time) bool {
	h := r.holds[seat]
	return !h.until.IsZero() && now.Before(h.until)
}

// lowestFreeSeat 最小空闲席位；满员返回 0。调用方持 s.mu。
// 未过期的保留席位视为被占（本人要回来坐的）；顺手清掉碰见的过期保留——
// 只是懒清扫，过期保留的"广播离开/散房"由 sweepOnce 负责。
func (r *Room) lowestFreeSeat(now time.Time) uint8 {
	for i := 1; i <= maxPlayers; i++ {
		if r.bySeat[i] != nil || r.matchReserved(i, now) {
			continue
		}
		if !r.holds[i].until.IsZero() {
			if now.Before(r.holds[i].until) {
				continue
			}
			r.holds[i] = seatHold{}
		}
		return uint8(i)
	}
	return 0
}

// reclaimSeatFor 找一个"名字+构建对得上"的未过期保留席位（本人换了新进程重进房：
// 普通 JOIN 也认保留位，坐回老席位）。没有就返回 0。调用方持 s.mu。
func (r *Room) reclaimSeatFor(name []byte, build uint16, now time.Time) uint8 {
	for i := 1; i <= maxPlayers; i++ {
		h := r.holds[i]
		if h.until.IsZero() || !now.Before(h.until) || r.bySeat[i] != nil {
			continue
		}
		if h.build < secureBuild && h.build == build && string(h.name[:]) == string(name) {
			return uint8(i)
		}
	}
	return 0
}

func (r *Room) broadcast(s *Server, except *Conn, frame []byte) {
	for i := 1; i <= maxPlayers; i++ {
		if c := r.bySeat[i]; c != nil && c != except {
			s.enqueue(c, frame)
		}
	}
}

type Server struct {
	releases            atomic.Pointer[releasewire.Document]
	matching            matchCoordinator
	observerBusy        atomic.Bool
	observerMemory      atomic.Int64
	observerBudgetMu    sync.Mutex
	observerBudgetAt    time.Time
	observerBudgetBytes int
	lookupRates         map[string]lookupRate
	lookupWindow        time.Time
	lookupCount         int
	privateHost         bool // local player hosting; public CLI keeps its existing leave policy
	mu                  sync.Mutex
	rooms               map[string]*Room
	connections         sync.Map
	stats               relayCounters
	status              statusCache
	ops                 operationsState
	punch               punchHub
	startedAt           time.Time
	gamePort            int

	pingInterval time.Duration
	idleTimeout  time.Duration
	holdDuration time.Duration
	logf         func(format string, args ...any)
}

func newServer(logf func(string, ...any)) *Server {
	return &Server{
		startedAt:    time.Now(),
		rooms:        make(map[string]*Room),
		pingInterval: time.Second,
		idleTimeout:  30 * time.Second,
		holdDuration: 60 * time.Second,
		logf:         logf,
	}
}

// holdGrace 保留秒数（PEER_OFFLINE 载荷，进 u8）。
func (s *Server) holdGrace() uint8 {
	grace := s.holdDuration / time.Second
	if grace > 255 {
		grace = 255
	}
	return uint8(grace)
}

func validRoomCode(code string) bool {
	if len(code) != roomCodeLen {
		return false
	}
	for i := 0; i < len(code); i++ {
		if !strings.ContainsRune(roomAlphabet, rune(code[i])) {
			return false
		}
	}
	return true
}

// newRoomCode 生成一个没被占用的房间码。调用方持 s.mu。
func (s *Server) newRoomCode() (string, bool) {
	for attempt := 0; attempt < 32; attempt++ {
		b := make([]byte, roomCodeLen)
		for i := range b {
			b[i] = roomAlphabet[rand.Intn(len(roomAlphabet))]
		}
		code := string(b)
		if _, exists := s.rooms[code]; !exists {
			return code, true
		}
	}
	return "", false
}

// handleCreate 建房：发房间码 + 1 号席位，回 WELCOME。已在房间里的连接再来建房直接无视。
func (s *Server) handleCreate(c *Conn, version, build uint16, name []byte) {
	s.mu.Lock()
	defer s.mu.Unlock()
	if c.room.Load() != nil {
		return
	}
	if version != protocolVersion {
		s.enqueue(c, encodeFrame(msgSrvReject, encodeReject(rejectProtocolVersion)))
		return
	}
	if !s.operations().Config.AcceptNewRooms || len(s.rooms) >= roomLimit {
		s.enqueue(c, encodeFrame(msgSrvReject, encodeReject(rejectServerBusy)))
		return
	}
	code, ok := s.newRoomCode()
	if !ok {
		s.enqueue(c, encodeFrame(msgSrvReject, encodeReject(rejectServerBusy)))
		return
	}
	r := &Room{code: code, host: c, hostSeat: 1, gateManaged: build >= secureBuild, joinOpen: true}
	if build >= sharedSeatBuild {
		r.sharedBuild = build
	}
	r.bySeat[1] = c
	c.build = build
	copy(c.name[:], name)
	c.seat = 1
	c.room.Store(r)
	s.rooms[code] = r
	s.enqueue(c, encodeFrame(msgSrvWelcome, encodeWelcome(1, 1, code, r.roster())))
	if !s.issueCredential(c) {
		delete(s.rooms, code)
		return
	}
	if r.sharedBuild != 0 {
		s.publishSharedRoster(r)
	}
	s.logf("room %s created by %s (build %d)", code, c.remoteAddr(), build)
}

// handleJoin 加入：码不区分大小写；优先坐回自己的保留位（名字+构建对得上的掉线席位），
// 否则取最小空闲席位（跳过别人的保留位）；回 WELCOME（含全部名册）并广播 PEER_JOIN。
func (s *Server) handleJoin(c *Conn, version, build uint16, name, rawCode []byte) {
	s.handleJoinFrom(c, version, build, name, rawCode, false)
}
func (s *Server) handleJoinFrom(c *Conn, version, build uint16, name, rawCode []byte, directory bool) {
	s.mu.Lock()
	defer s.mu.Unlock()
	if c.room.Load() != nil {
		return
	}
	if version != protocolVersion {
		s.enqueue(c, encodeFrame(msgSrvReject, encodeReject(rejectProtocolVersion)))
		return
	}
	code := strings.ToUpper(string(rawCode))
	if !validRoomCode(code) {
		s.enqueue(c, encodeFrame(msgSrvReject, encodeReject(rejectBadCode)))
		return
	}
	r := s.rooms[code]
	if r == nil {
		s.enqueue(c, encodeFrame(msgSrvReject, encodeReject(rejectRoomNotFound)))
		return
	}
	if r.sharedBuild != 0 {
		s.joinSharedRoom(r, c, build, name, directory)
		return
	}
	if build >= sharedSeatBuild {
		s.enqueue(c, encodeFrame(msgSrvReject, encodeReject(rejectBuildMismatch)))
		return
	}
	if r.host != nil && r.host.build >= watchRoomBuild && r.host.build != build {
		s.enqueue(c, encodeFrame(msgSrvReject, encodeReject(rejectBuildMismatch)))
		return
	}
	if r.watchingRoom() && (r.started || r.gateManaged && !r.joinOpen || r.lowestFreeSeat(time.Now()) == 0) && r.host.build == build && (!directory || r.public) {
		slot := r.freeViewer()
		if slot == 0 {
			s.enqueue(c, encodeFrame(msgSrvReject, encodeReject(rejectRoomFull)))
			return
		}
		c.build = build
		copy(c.name[:], name)
		s.addRoomViewer(r, c, slot)
		return
	}
	if directory && (!r.public || r.started || r.host == nil || r.host.build != build) {
		s.enqueue(c, encodeFrame(msgSrvReject, encodeReject(rejectJoinClosed)))
		return
	}
	now := time.Now()
	if r.gateManaged && (!r.joinOpen || r.host == nil) {
		s.enqueue(c, encodeFrame(msgSrvReject, encodeReject(rejectJoinClosed)))
		return
	}
	if r.gateManaged && r.host.build != build {
		s.enqueue(c, encodeFrame(msgSrvReject, encodeReject(rejectBuildMismatch)))
		return
	}
	seat := uint8(0)
	// A public name never authorizes reclaiming a protected seat.
	if build < secureBuild {
		seat = r.reclaimSeatFor(name, build, now)
	}
	if seat != 0 {
		r.holds[seat] = seatHold{} // 本人回来了，保留消费掉
	} else {
		seat = r.lowestFreeSeat(now)
	}
	if seat == 0 {
		s.enqueue(c, encodeFrame(msgSrvReject, encodeReject(rejectRoomFull)))
		return
	}
	c.build = build
	copy(c.name[:], name)
	c.seat = seat
	c.room.Store(r)
	r.bySeat[seat] = c
	s.enqueue(c, encodeFrame(msgSrvWelcome, encodeWelcome(seat, r.hostSeat, code, r.roster())))
	s.issueCredential(c)
	if r.flow.started && (r.flow.phase == flowBattle || r.flow.phase == flowVerify || r.flow.phase == flowComplete) {
		r.roundWaitMask |= 1 << seat
	}
	s.publishFlow(r)
	r.broadcast(s, c, encodeFrame(msgSrvPeerJoin, encodePeerJoin(rosterEntry{seat: seat, build: build, name: c.name})))
	s.logf("room %s: %s joined seat %d (build %d)", code, c.remoteAddr(), seat, build)
}

// handleSwapCommit 换位落实：交换两席的连接映射，然后全房广播（含提交者自己）——
// 所有人只认这条广播执行置换，天然免双重应用。
func (s *Server) handleSwapCommit(c *Conn, a, b uint8) {
	s.handleSwapCommitWithTerm(c, a, b, 0, 0, 0)
}
func (s *Server) handleSwapCommitWithTerm(c *Conn, a, b uint8, term, epoch, request uint32) {
	s.mu.Lock()
	defer s.mu.Unlock()
	r := c.room.Load()
	if r == nil || (r.flow.enabled && term != r.flow.term) {
		return
	}
	if r.flow.enabled {
		if r.flow.phase == flowLobby {
			// Lobby consent uses the legacy request/reply, without a preparation
			// revision. Bind its commit to this round and the sender's old seat;
			// a repeated commit cannot toggle the completed exchange back.
			if epoch != r.flow.epoch || request != 0 || a != c.seat {
				return
			}
		} else if r.flow.phase != flowSetup || epoch != r.flow.epoch || request == 0 || request != r.flow.prepRequest || r.flow.prepPhase != 3 || r.flow.prepCommitted || !((a == r.flow.prepA && b == r.flow.prepB) || (a == r.flow.prepB && b == r.flow.prepA)) {
			return
		}
	}
	if a < 1 || a > maxPlayers || b < 1 || b > maxPlayers || a == b {
		return
	}
	ca, cb := r.bySeat[a], r.bySeat[b]
	if ca == nil || cb == nil || ca.seatObserver || cb.seatObserver {
		return
	}
	if c != ca && c != cb {
		s.logf("room %s: seat %d tried to swap seats %d/%d it doesn't own - dropped", r.code, c.seat, a, b)
		return
	}
	if r.flow.enabled && r.flow.phase == flowSetup {
		r.flow.prepCommitted = true
	}
	r.bySeat[a], r.bySeat[b] = cb, ca
	r.matchSeats[a], r.matchSeats[b] = r.matchSeats[b], r.matchSeats[a]
	waitA, waitB := r.roundWaitMask&(1<<a) != 0, r.roundWaitMask&(1<<b) != 0
	r.roundWaitMask &^= (1 << a) | (1 << b)
	if waitA {
		r.roundWaitMask |= 1 << b
	}
	if waitB {
		r.roundWaitMask |= 1 << a
	}
	for _, mask := range []*uint8{&r.flow.done, &r.flow.ack, &r.flow.applied} {
		va, vb := *mask&(1<<a) != 0, *mask&(1<<b) != 0
		*mask &^= (1 << a) | (1 << b)
		if va {
			*mask |= 1 << b
		}
		if vb {
			*mask |= 1 << a
		}
	}
	ca.seat, cb.seat = b, a
	if r.hostSeat == a {
		r.hostSeat = b
	} else if r.hostSeat == b {
		r.hostSeat = a
	}
	r.broadcast(s, nil, encodeFrame(msgSrvSeatSwap, encodeSeatSwap(a, b)))
	if r.flow.enabled {
		s.publishFlow(r)
	}
	s.logf("room %s: seats %d and %d swapped", r.code, a, b)
}

// handleRejoin 重连受理（MOD_BUILD 39）。两种情形：
//   - 快路径（旧连接还挂着，多半是抖动）：名字+构建对得上就静默换掉旧连接，
//     不发 PEER_OFFLINE——队友全程无感；广播 PEER_BACK 让大家把状态补给它。
//   - 保留路径（席位在保留期内）：核对名字+构建，消费保留，回 WELCOME，广播 PEER_BACK。
//
// 拒绝分两种：名字/构建对不上 = REJOIN_SEAT_MISMATCH（防顶号）；
// 房间没了/席位既没人也没保留 = REJOIN_UNAVAILABLE。
func (s *Server) handleRejoin(c *Conn, version, build uint16, name, rawCode []byte, seat uint8) {
	s.mu.Lock()
	defer s.mu.Unlock()
	if c.room.Load() != nil {
		return
	}
	if version != protocolVersion {
		s.enqueue(c, encodeFrame(msgSrvReject, encodeReject(rejectProtocolVersion)))
		return
	}
	code := strings.ToUpper(string(rawCode))
	if !validRoomCode(code) {
		s.enqueue(c, encodeFrame(msgSrvReject, encodeReject(rejectBadCode)))
		return
	}
	r := s.rooms[code]
	if r == nil || seat < 1 || seat > maxPlayers {
		s.enqueue(c, encodeFrame(msgSrvReject, encodeReject(rejectRejoinUnavailable)))
		return
	}
	now := time.Now()
	old := r.bySeat[seat]
	if r.sharedBuild != 0 {
		s.rejoinSharedRoom(r, c, old, seat, name, build, now)
		return
	}
	if build >= watchRoomBuild && r.flow.started {
		if s.rejoinCombatAsViewer(r, c, old, seat, name, build, now) {
			return
		}
	}
	fast := old != nil
	if fast {
		if old.build >= secureBuild && !sameCredential(old.credential, c.credential) {
			s.enqueue(c, encodeFrame(msgSrvReject, encodeReject(rejectRejoinSeatMismatch)))
			return
		}
		if old.build != build || string(old.name[:]) != string(name) {
			s.enqueue(c, encodeFrame(msgSrvReject, encodeReject(rejectRejoinSeatMismatch)))
			s.logf("room %s: rejoin seat %d rejected (identity mismatch on live seat)", r.code, seat)
			return
		}
		// 静默替换：旧连接退场时什么都不广播（removeConn 看 replaced；room 置空后
		// 它连 removeConn 的主体都进不来）。
		c.flow = old.flow
		old.replaced.Store(true)
		old.room.Store(nil)
		old.close()
	} else {
		if !r.holdActive(seat, now) {
			s.enqueue(c, encodeFrame(msgSrvReject, encodeReject(rejectRejoinUnavailable)))
			return
		}
		h := r.holds[seat]
		if h.build >= secureBuild && !sameCredential(h.credential, c.credential) {
			s.enqueue(c, encodeFrame(msgSrvReject, encodeReject(rejectRejoinSeatMismatch)))
			return
		}
		if h.build != build || string(h.name[:]) != string(name) {
			s.enqueue(c, encodeFrame(msgSrvReject, encodeReject(rejectRejoinSeatMismatch)))
			s.logf("room %s: rejoin seat %d rejected (identity mismatch on held seat)", r.code, seat)
			return
		}
		c.flow = h.flow
		r.holds[seat] = seatHold{} // 保留消费掉
	}
	c.build = build
	copy(c.name[:], name)
	c.seat = seat
	c.room.Store(r)
	r.bySeat[seat] = c
	if r.flow.started && (r.flow.phase == flowBattle || r.flow.phase == flowVerify || r.flow.phase == flowComplete) {
		r.roundWaitMask |= 1 << seat
	} else if r.flow.enabled {
		r.roundWaitMask &^= 1 << seat
	}
	if r.flow.enabled && r.host == nil {
		// An empty room can be rejoined through any protected held seat.
		// Select an online authority even if its battle participation still waits.
		s.electFlowHost(r)
	} else if seat == r.hostSeat {
		r.host = c // 房主归位（快慢路径都可能：房主掉线也进保留期）
	}
	s.enqueue(c, encodeFrame(msgSrvWelcome, encodeWelcome(seat, r.hostSeat, code, r.roster())))
	s.issueCredential(c)
	s.publishFlow(r)
	r.broadcast(s, c, encodeFrame(msgSrvPeerBack, encodePeerBack(rosterEntry{seat: seat, build: build, name: c.name})))
	if fast {
		s.logf("room %s: seat %d reconnected on a live link (old conn replaced)", r.code, seat)
	} else {
		s.logf("room %s: seat %d reconnected from hold", r.code, seat)
	}
}

// forward 游戏帧：校验来源席位（防冒名）后逐字节转给 dst 席位；不合法就丢。
func (s *Server) forward(c *Conn, typ uint16, payload []byte) {
	if len(payload) < 2 {
		return
	}
	s.mu.Lock()
	defer s.mu.Unlock()
	r := c.room.Load()
	if r == nil {
		return
	}
	if r.flow.enabled && r.flow.started {
		return
	}
	if typ == 30 || typ == 31 {
		s.routeObserver(r, c, typ, payload, false)
		return
	}
	if c.watchSlot != 0 || c.seatObserver {
		return
	}
	src := payload[0]
	if src != c.seat {
		s.logf("dropped %#x with bogus src %d (connection sits at seat %d)", typ, src, c.seat)
		return
	}
	dst := payload[1]
	if dst < 1 || dst > maxPlayers || dst == src {
		s.logf("dropped %#x to bad dst %d", typ, dst)
		return
	}
	t := r.bySeat[dst]
	if t == nil {
		s.logf("dropped %#x to empty seat %d", typ, dst)
		return
	}
	if typ == 3 || typ == 14 {
		if c != r.host || r.connectedPlayers(typ == 3) < 2 {
			s.logf("room %s: rejected start without host and two live players", r.code)
			return
		}
		if typ == 3 {
			r.roundWaitMask = 0
			r.started = true
		}
	}
	if typ == 27 && c == r.host && len(payload) == 7 {
		r.roundWaitMask = payload[6] & ^(uint8(1) << r.hostSeat)
	}
	if s.enqueue(t, encodeFrame(typ, payload)) {
		s.stats.forwarded.Add(1)
	}
}

func (r *Room) connectedPlayers(nextRound bool) int {
	count := 0
	for seat := 1; seat <= maxPlayers; seat++ {
		player := r.bySeat[seat]
		if player != nil && !player.seatObserver && !player.left.Load() && !player.replaced.Load() &&
			(nextRound || r.roundWaitMask&(uint8(1)<<uint8(seat)) == 0) {
			count++
		}
	}
	return count
}

// removeConn 连接断了/退房：清席位，然后按"怎么断的"分流（MOD_BUILD 39 起）：
//   - replaced（被重连静默换掉）：什么都不广播，席位已归新连接；
//   - left（收到过 LEAVE_ROOM，体面退房）：不设保留——房主散房、其他人广播 PEER_LEAVE；
//   - 其余（掉线/闲死踢/进程崩）：席位进保留期，广播 PEER_OFFLINE；房主同理
//     （房主指针清空，保留过期还没回来才散房，见 sweepRoom）。
//
// 可重入安全：连接已不在房里时直接返回。
func (s *Server) removeConn(c *Conn, reason uint8) {
	c.close()
	s.mu.Lock()
	defer s.mu.Unlock()
	r := c.room.Load()
	if r == nil {
		return
	}
	s.clearObserverConn(r, c)
	s.punchDrop(r, c)
	c.room.Store(nil)
	if c.watchSlot != 0 {
		s.removeRoomViewer(r, c)
		return
	}
	if r.sharedBuild != 0 {
		s.removeSharedMember(r, c, reason)
		return
	}
	s.releaseWatchReservation(r, c)
	seat := c.seat
	if seat >= 1 && seat <= maxPlayers && r.bySeat[seat] == c {
		r.bySeat[seat] = nil
	}

	if c.replaced.Load() {
		s.logf("room %s: seat %d replaced connection cleaned up silently", r.code, seat)
		return
	}
	graceful := c.left.Load()
	if r.flow.enabled {
		r.flow.done &^= 1 << seat
		r.flow.ack &^= 1 << seat
		r.flow.applied &^= 1 << seat
		if r.flow.started {
			r.roundWaitMask |= 1 << seat
		}
		s.resetFlowBarrier(r)
	}
	if graceful {
		r.roundWaitMask &^= 1 << seat
	}

	if r.host == c {
		if graceful && (s.privateHost || c.build >= watchRoomBuild) && r.flow.enabled {
			r.host = nil
			r.holds[seat] = seatHold{}
			r.broadcast(s, nil, encodeFrame(msgSrvPeerLeave, encodePeerLeave(seat, reason)))
			s.electFlowHost(r)
			if r.empty() {
				s.closeRoomViewers(r, roomClosedHostLeft)
				delete(s.rooms, r.code)
				return
			}
			s.checkFlowBarrier(r)
			s.publishFlow(r)
			return
		}
		if !graceful {
			// 房主掉线：保留席位，等重连；房间暂时由服务器兜着开
			r.host = nil
			if seat >= 1 && seat <= maxPlayers {
				r.holds[seat] = seatHold{flow: c.flow, name: c.name, build: c.build, credential: c.credential, until: time.Now().Add(s.holdDuration)}
				s.logf("room %s: host (seat %d) dropped - holding the room %v for a rejoin", r.code, seat, s.holdDuration)
				r.broadcast(s, nil, encodeFrame(msgSrvPeerOffline, encodePeerOffline(seat, s.holdGrace())))
				if r.flow.enabled {
					s.electFlowHost(r)
					s.checkFlowBarrier(r)
					s.publishFlow(r)
				}
			}
			return
		}
		s.logf("room %s closed (host left)", r.code)
		s.closeRoomViewers(r, roomClosedHostLeft)
		for i := 1; i <= maxPlayers; i++ {
			if o := r.bySeat[i]; o != nil {
				o.room.Store(nil)
				s.enqueueAndClose(o, encodeFrame(msgSrvRoomClosed, encodeRoomClosed(roomClosedHostLeft)))
			}
		}
		delete(s.rooms, r.code)
		return
	}

	if graceful {
		s.logf("room %s: seat %d left (reason %d)", r.code, seat, reason)
		r.broadcast(s, c, encodeFrame(msgSrvPeerLeave, encodePeerLeave(seat, reason)))
		if r.flow.enabled {
			s.checkFlowBarrier(r)
			s.publishFlow(r)
		}
		return
	}
	if seat >= 1 && seat <= maxPlayers {
		r.holds[seat] = seatHold{flow: c.flow, name: c.name, build: c.build, credential: c.credential, until: time.Now().Add(s.holdDuration)}
	}
	s.logf("room %s: seat %d dropped (reason %d) - held %v for a rejoin", r.code, seat, reason, s.holdDuration)
	r.broadcast(s, c, encodeFrame(msgSrvPeerOffline, encodePeerOffline(seat, s.holdGrace())))
	if r.flow.enabled {
		s.checkFlowBarrier(r)
		s.publishFlow(r)
	}
}

// sweepLoop 周期性结算过期保留（main 里起一条；测试直接调 sweepOnce，不开这个）。
func (s *Server) sweepLoop() {
	ticker := time.NewTicker(1500 * time.Millisecond)
	defer ticker.Stop()
	for range ticker.C {
		s.sweepOnce(time.Now())
	}
}

// sweepOnce 清扫一遍全部房间：过期的保留结算掉（广播离开 / 房主没回来就散房）、
// 没人也没保留的房间删掉。纯函数（只吃 now），测试直接调，不依赖真实时钟。
func (s *Server) sweepOnce(now time.Time) {
	s.mu.Lock()
	defer s.mu.Unlock()
	for code, r := range s.rooms {
		if s.sweepRoom(r, now) {
			delete(s.rooms, code)
		}
	}
}

// sweepRoom 结算一个房间里过期的保留；返回 true = 这个房间该删了。调用方持 s.mu。
func (s *Server) sweepRoom(r *Room, now time.Time) bool {
	s.settleWatchAdmissions(r, now)
	for i, v := range r.observer {
		if v != nil {
			if observerExpired(v, now) || r.watchPeer(v.source.watchRoute()) != v.source || r.watchPeer(v.viewer.watchRoute()) != v.viewer || v.term != r.flow.term && r.flow.enabled || v.epoch != r.flow.epoch && r.flow.enabled {
				s.clearObserverAssembly(v)
				v.viewer.observer.clear(s)
				r.observer[i] = nil
			} else if observerAssemblyExpired(v, now) {
				s.clearObserverAssembly(v)
			}
		}
	}

	r.updateFlowRecovery(now, s.holdDuration)
	if r.sharedBuild == 0 && !r.flow.recoveryUntil.IsZero() && !now.Before(r.flow.recoveryUntil) {
		// No empty-mask victory and no automatic restart. End only the stranded
		// room and let the remaining clients explicitly create a new game.
		for seat := 1; seat <= maxPlayers; seat++ {
			if c := r.bySeat[seat]; c != nil {
				c.room.Store(nil)
				s.enqueueAndClose(c, encodeFrame(msgSrvRoomClosed, encodeRoomClosed(roomClosedNoBattlePlayers)))
			}
		}
		s.closeRoomViewers(r, roomClosedNoBattlePlayers)
		s.logf("room %s closed (all combatants gone; reconnect grace ended)", r.code)
		return true
	}
	for seat := 1; seat <= maxPlayers; seat++ {
		h := r.holds[seat]
		if h.until.IsZero() || now.Before(h.until) {
			continue
		}
		r.holds[seat] = seatHold{}
		r.roundWaitMask &^= 1 << seat
		if r.bySeat[seat] != nil {
			continue // 席位已被新人占用（join 的正常回收），保留作废就行
		}
		if r.sharedBuild == 0 && uint8(seat) == r.hostSeat && r.host == nil {
			// 房主保留过期还没回来：房间散伙
			s.closeRoomViewers(r, roomClosedHostLeft)
			s.logf("room %s closed (host never came back from the rejoin hold)", r.code)
			for i := 1; i <= maxPlayers; i++ {
				if o := r.bySeat[i]; o != nil {
					o.room.Store(nil)
					s.enqueueAndClose(o, encodeFrame(msgSrvRoomClosed, encodeRoomClosed(roomClosedHostLeft)))
				}
			}
			return true
		}
		s.logf("room %s: seat %d rejoin window expired - releasing the seat", r.code, seat)
		r.broadcast(s, nil, encodeFrame(msgSrvPeerLeave, encodePeerLeave(uint8(seat), peerLeaveTimeout)))
		if r.flow.enabled {
			s.checkFlowBarrier(r)
			s.publishFlow(r)
		}
	}
	if r.empty() {
		s.closeRoomViewers(r, roomClosedHostLeft)
		return true
	}
	return false
}

// empty 房间里既没有连接、也没有任何保留（该删了）。
func (r *Room) empty() bool {
	if r.host != nil {
		return false
	}
	for i := 1; i <= maxPlayers; i++ {
		if r.bySeat[i] != nil || !r.holds[i].until.IsZero() || r.matchReserved(i, time.Now()) {
			return false
		}
	}
	return true
}

// enqueue 投一帧进连接的写队列（缓冲队列是每连接唯一的写手，帧才不会交错）。
// 队列满 = 这客户端卡死了：断它。
func (s *Server) enqueue(c *Conn, frame []byte) bool {
	// v1 display snapshots are optional and independently refreshed. Never let
	// them consume the 16 slots reserved for gameplay/control or disconnect an
	// otherwise recoverable link. Fragment gaps are handled by the old client.
	if legacyObserverSnapshot(frame) && len(c.send) >= cap(c.send)-16 {
		s.stats.queueDrops.Add(1)
		return false
	}
	select {
	case <-c.done:
		return false
	case c.send <- outMsg{frame: frame}:
		return true
	default:
		s.stats.queueDrops.Add(1)
		s.logf("write queue full for %s - dropping the connection", c.remoteAddr())
		c.close()
		return false
	}
}

// enqueueAndClose 投一帧并让写循环写完它再关（ROOM_CLOSED 这类"遗言"帧专用）。
func (s *Server) enqueueAndClose(c *Conn, frame []byte) {
	select {
	case <-c.done:
	case c.send <- outMsg{frame: frame, closeAfter: true}:
	default:
		s.stats.queueDrops.Add(1)
		s.logf("write queue full for %s - dropping the connection", c.remoteAddr())
		c.close()
	}
}
