// Package releasewire verifies the independent, read-only download channel.
package releasewire

import (
	"bytes"
	"crypto/ed25519"
	_ "embed"
	"encoding/binary"
	"encoding/hex"
	"errors"
	"strings"
	"time"
	"unicode/utf8"
)

const MaxBytes = 4096

//go:embed public.hex
var keyHex string

//go:embed initial.hex
var initialHex string

func Initial() []byte {
	b, _ := hex.DecodeString(strings.TrimSpace(initialHex))
	return b
}

type Document struct {
	Revision uint64
	Expires  int64
	Blob     []byte
}

func Verify(blob []byte, now time.Time) (*Document, error) {
	key, err := hex.DecodeString(strings.TrimSpace(keyHex))
	if err != nil || len(key) != ed25519.PublicKeySize {
		return nil, errors.New("bad release public key")
	}
	return check(blob, key, now)
}

func check(blob []byte, key ed25519.PublicKey, now time.Time) (*Document, error) {
	invalid := errors.New("invalid download manifest")
	if len(blob) < 29+ed25519.SignatureSize || len(blob) > MaxBytes || string(blob[:8]) != "PVZLINK1" {
		return nil, invalid
	}
	end := len(blob) - ed25519.SignatureSize
	if !ed25519.Verify(key, blob[:end], blob[end:]) {
		return nil, invalid
	}
	rev := binary.LittleEndian.Uint64(blob[8:])
	expires := int64(binary.LittleEndian.Uint64(blob[16:]))
	if rev == 0 || expires <= now.Unix() {
		return nil, errors.New("expired or unversioned download manifest")
	}
	r := bytes.NewReader(blob[28:end])
	field := func(max int, optional bool) (string, bool) {
		var n uint16
		if binary.Read(r, binary.LittleEndian, &n) != nil || (!optional && n == 0) || int(n) > max || int(n) > r.Len() {
			return "", false
		}
		b := make([]byte, n)
		r.Read(b)
		if !utf8.Valid(b) {
			return "", false
		}
		for _, c := range b {
			if c < 32 || c == 127 {
				return "", false
			}
		}
		return string(b), true
	}
	if _, ok := field(48, false); !ok {
		return nil, invalid
	}
	if _, ok := field(320, true); !ok {
		return nil, invalid
	}
	count, err := r.ReadByte()
	if err != nil || count < 2 || count > 6 {
		return nil, invalid
	}
	var platforms [2]int
	seen := map[string]bool{}
	for i := byte(0); i < count; i++ {
		platform, e := r.ReadByte()
		if e != nil || platform > 1 || platforms[platform] >= 3 {
			return nil, invalid
		}
		platforms[platform]++
		if _, ok := field(128, false); !ok {
			return nil, invalid
		}
		link, ok := field(256, false)
		if !ok || seen[link] || !approved(link) {
			return nil, invalid
		}
		seen[link] = true
		if code, ok := field(32, true); !ok || !token(code) {
			return nil, invalid
		}
	}
	if r.Len() != 0 || platforms[0] == 0 || platforms[1] == 0 {
		return nil, invalid
	}
	return &Document{rev, expires, bytes.Clone(blob)}, nil
}

func token(s string) bool {
	for _, c := range s {
		if !(c >= 'a' && c <= 'z' || c >= 'A' && c <= 'Z' || c >= '0' && c <= '9' || c == '_' || c == '-') {
			return false
		}
	}
	return true
}
func approved(link string) bool {
	for _, prefix := range []string{"https://pan.quark.cn/s/", "https://pan.baidu.com/s/", "https://www.123pan.com/s/"} {
		if id, ok := strings.CutPrefix(link, prefix); ok && id != "" && token(id) {
			return true
		}
	}
	return false
}
