package main

import (
	"bytes"
	"encoding/binary"
	"os"
	"path/filepath"
	"pvzrelay/internal/releasewire"
	"testing"
	"time"
)

func TestDownloadBeforeRoom(t *testing.T) {
	s, addr := startTestServer(t, nil)
	dir := t.TempDir()
	tick := s.watchReleases(filepath.Join(dir, "operations.json"))
	data := releasewire.Initial()
	now := time.Date(2026, 12, 30, 0, 0, 0, 0, time.UTC)
	if err := s.installReleaseLinks(data, now); err != nil {
		t.Fatal(err)
	}
	initial := s.releases.Load()
	copy := *initial
	copy.Expires = time.Now().Add(time.Hour).Unix()
	s.releases.Store(&copy)
	if err := os.WriteFile(filepath.Join(dir, "release-links.bin"), []byte("incomplete"), 0600); err != nil {
		t.Fatal(err)
	}
	tick(now)
	if s.releases.Load() != &copy {
		t.Fatal("bad file discarded good revision")
	}
	q := newTestClient(t, addr)
	q.send(msgCliReleaseLinks, []byte{1, 0})
	var response []byte
	for i := 0; ; i++ {
		f := q.next(time.Second)
		if f.typ != msgSrvReleaseLinks || len(f.payload) < 9 || len(f.payload) > 248 {
			t.Fatal("invalid download response")
		}
		get := func(n int) int { return int(binary.LittleEndian.Uint16(f.payload[n:])) }
		if get(0) != 1 || get(2) != i || get(6) != len(f.payload)-8 {
			t.Fatal("invalid chunk")
		}
		response = append(response, f.payload[8:]...)
		if i+1 == get(4) {
			break
		}
	}
	if !bytes.Equal(data, response) {
		t.Fatal("download truncated")
	}
	q.expectClosed(time.Second)
	s.releases.Store(&releasewire.Document{Revision: 2, Expires: time.Now().Unix() - 1, Blob: data})
	if err := s.installReleaseLinks(data, now); err == nil {
		t.Fatal("rollback allowed")
	}
	c := newTestClient(t, addr)
	c.send(msgCliReleaseLinks, []byte{1, 0})
	f := c.next(time.Second)
	if f.typ != msgSrvReleaseLinks || !bytes.Equal(f.payload, []byte{1, 0, 0, 0, 0, 0, 0, 0}) {
		t.Fatal("expired offer")
	}
	c.expectClosed(time.Second)
}
