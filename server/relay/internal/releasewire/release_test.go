package releasewire

import (
	"bytes"
	"crypto/ed25519"
	"crypto/rand"
	"testing"
	"time"
)

func TestIndependentDownloads(t *testing.T) {
	at := time.Date(2026, 12, 30, 0, 0, 0, 0, time.UTC)
	data := Initial()
	doc, err := Verify(data, at)
	if err != nil || doc.Revision != 1 {
		t.Fatal("first publication", err)
	}
	if _, err = Verify(data, time.Unix(doc.Expires, 0)); err == nil {
		t.Fatal("expired")
	}
	if _, err = Verify(data[:12], at); err == nil {
		t.Fatal("truncated")
	}
	data[33] ^= 1
	if _, err = Verify(data, at); err == nil {
		t.Fatal("tampered")
	}
	pub, priv, _ := ed25519.GenerateKey(rand.Reader)
	raw := Initial()
	for _, test := range []struct{ from, to string }{
		{"pan.quark.cn", "abc.quark.cn"}, {"https://", "http: //"}, {"cn/s/", "cn/@/"}, {"3027f590cc48", "e174e2bed0c9"},
	} {
		body := bytes.Replace(raw[:len(raw)-64], []byte(test.from), []byte(test.to), 1)
		signed := append(bytes.Clone(body), ed25519.Sign(priv, body)...)
		if _, err = check(signed, pub, at); err == nil {
			t.Errorf("invalid link passed %v", test)
		}
	}
}
