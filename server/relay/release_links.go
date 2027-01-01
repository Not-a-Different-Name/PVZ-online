package main

import (
	"bytes"
	"encoding/binary"
	"errors"
	"os"
	"path/filepath"
	"pvzrelay/internal/releasewire"
	"time"
)

// Control messages have their own format version; a room or a matching build is not required.
const msgCliReleaseLinks = 0xF030
const msgSrvReleaseLinks = 0xF031

func (s *Server) installReleaseLinks(blob []byte, now time.Time) error {
	next, err := releasewire.Verify(blob, now)
	if err != nil {
		return err
	}
	if prev := s.releases.Load(); prev != nil && next.Revision <= prev.Revision {
		if next.Revision == prev.Revision && bytes.Equal(prev.Blob, next.Blob) {
			return nil
		}
		return errors.New("increase download revision before changing a link")
	}
	s.releases.Store(next)
	return nil
}

// Called only by the operations sampler. A bad or partial file does not affect rooms,
// node discovery or the last valid release. No management API is exposed.
func (s *Server) watchReleases(configPath string) func(time.Time) {
	if err := s.installReleaseLinks(releasewire.Initial(), time.Now()); err != nil {
		s.logf("embedded download links unavailable: %v", err)
	}
	if configPath == "" {
		return func(time.Time) {}
	}
	path := filepath.Join(filepath.Dir(configPath), "release-links.bin")
	var previous []byte
	var lastError string
	return func(now time.Time) {
		blob, err := readBoundedFile(path, releasewire.MaxBytes)
		if err == nil {
			if bytes.Equal(previous, blob) && len(previous) > 0 {
				return
			}
			previous = blob
			err = s.installReleaseLinks(blob, now)
		}
		if err != nil {
			if !os.IsNotExist(err) && lastError != err.Error() {
				s.logf("download file rejected: %v", err)
			}
			lastError = err.Error()
			return
		}
		lastError = ""
		s.logf("download revision %d ready", s.releases.Load().Revision)
	}
}

func (s *Server) handleReleaseLinks(c *Conn, p []byte) {
	if len(p) != 2 || binary.LittleEndian.Uint16(p) != 1 {
		s.dropBadControl(c, msgCliReleaseLinks)
		return
	}
	if c.room.Load() != nil {
		return
	}
	doc := s.releases.Load()
	if doc == nil || time.Now().Unix() >= doc.Expires {
		s.enqueueAndClose(c, encodeFrame(msgSrvReleaseLinks, []byte{1, 0, 0, 0, 0, 0, 0, 0}))
		return
	}
	total := (len(doc.Blob) + catalogChunkBytes - 1) / catalogChunkBytes
	for i := 0; i < total; i++ {
		start := i * catalogChunkBytes
		chunk := doc.Blob[start:min(start+catalogChunkBytes, len(doc.Blob))]
		var packet buf
		packet.u16(1)
		packet.u16(uint16(i))
		packet.u16(uint16(total))
		packet.u16(uint16(len(chunk)))
		packet.raw(chunk)
		frame := encodeFrame(msgSrvReleaseLinks, packet.b)
		if i+1 == total {
			s.enqueueAndClose(c, frame)
		} else {
			s.enqueue(c, frame)
		}
	}
}
