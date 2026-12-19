package main

import (
	"crypto/ed25519"
	"crypto/rand"
	"encoding/hex"
	"encoding/json"
	"net/http"
	"net/http/httptest"
	"os"
	"path/filepath"
	"testing"
	"time"
)

func TestSignedFeedAndMirror(t *testing.T) {
	root, private, e := ed25519.GenerateKey(rand.Reader)
	must(e)
	pub, worker, e := ed25519.GenerateKey(rand.Reader)
	must(e)
	old, uri := publicKey, origin
	defer func() { publicKey, origin = old, uri }()
	publicKey = hex.EncodeToString(root)
	signer := hex.EncodeToString(pub)
	sign := func(key ed25519.PrivateKey, msg string) string {
		return hex.EncodeToString(ed25519.Sign(key, []byte(msg)))
	}
	cert := sign(private, "xlpm-key-1\n"+signer)
	raw := fixture("author.math", "1.0.0")
	digest := hash(raw)
	record := Record{Name: "author.math", Version: "1.0.0", ID: 1, Seq: 1, Status: "published", ABI: "1", Targets: "win_x64",
		Digest: digest, Signer: signer, Certificate: cert, Signature: sign(worker, digest), Bytes: len(raw)}
	makePage := func(base, next, age int64, rows ...Record) signedPage {
		issue := time.Now().Unix() - age
		if rows == nil {
			rows = []Record{}
		}
		body := string(pretty(feedPage{Format: "xlpm-index-1", Base: base, Next: next, Head: next, Issued: issue, Expires: issue + 600, Items: rows}))
		return signedPage{Key: publicKey, Signer: signer, Certificate: cert, Payload: body, Signature: sign(worker, "xlpm-index-1\n"+body)}
	}
	var v registryView
	frozen := makePage(0, 1, 900, record)
	v.apply(frozen)
	rejects(t, "expired", v.checkFresh)
	rejects(t, "cursor", func() { v.apply(makePage(2, 3, 0)) })
	wrong := makePage(1, 1, 0)
	wrong.Payload += " "
	rejects(t, "signature", func() { v.apply(wrong) })
	rejects(t, "signature", func() { trustedSigner(signer, record.Signature) })
	temp := t.TempDir()
	mirror := filepath.Join(temp, "mirror")
	c := projectFixture(t)
	c.Command, c.Source, c.Out = "mirror", "", mirror
	head := int64(1)
	reads := 0
	var since string
	server := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		if r.Header.Get("Authorization") != "" {
			t.Error("unexpected token")
		}
		switch r.URL.Path {
		case "/index":
			since = r.URL.Query().Get("since")
			page := makePage(0, head, 0, record)
			if since == "1" {
				if head == 1 {
					page = makePage(1, 1, 0)
				} else {
					removed := record
					removed.Status = "blocked"
					removed.Seq = 2
					page = makePage(1, 2, 0, removed)
				}
			}
			json.NewEncoder(w).Encode(map[string]any{"code": 0, "data": page})
		case "/archive":
			reads++
			w.Write(raw)
		default:
			http.NotFound(w, r)
		}
	}))
	defer server.Close()
	origin = server.URL + "/"
	c.run()
	first := read(filepath.Join(mirror, "signed-index.json"))
	c.run()
	if reads != 1 || since != "1" {
		t.Fatalf("no incremental reuse: reads=%d since=%s", reads, since)
	}
	client := projectFixture(t)
	client.Command, client.Source, client.Mirror, client.Offline, client.Arg = "add", "", mirror, true, "author.math"
	client.run()
	client.Command = "verify"
	client.Arg = ""
	client.run()
	head = 2
	c.run()
	if exists(filepath.Join(mirror, "objects", digest+".xlpkg")) {
		t.Fatal("revoked bytes left in the active mirror")
	}
	client.Command = "sync"
	client.run()
	client.Command = "verify"
	rejects(t, "quarantined", func() { client.run() })
	atomic(filepath.Join(mirror, "signed-index.json"), first)
	client.Command = "search"
	rejects(t, "older mirror", func() { client.run() })
	atomic(filepath.Join(mirror, "signed-index.json"), pretty([]signedPage{frozen}))
	client.Cache = filepath.Join(temp, "clean")
	rejects(t, "expired", func() { client.run() })
}

func TestOriginRules(t *testing.T) {
	c := projectFixture(t)
	p := filepath.Join(t.TempDir(), "policy.json")
	t.Setenv("XLPM_POLICY", p)
	atomic(p, []byte(`{"namespaces":{"demo":"xlang-official"}}`))
	c.Command = "add"
	c.Arg = "demo.math"
	atomic(filepath.Join(c.Source, "demo.math-1.0.0.xlpkg"), fixture("demo.math", "1.0.0"))
	rejects(t, "source policy", func() { c.run() })
	atomic(p, []byte(`{"sources":["local"]}`))
	c.run()
	c.Command = "verify"
	c.Arg = ""
	atomic(p, []byte(`{"sources":["sdk"]}`))
	rejects(t, "source policy", func() { c.run() })
	must(os.Remove(p))
	rejects(t, "policy.json", func() { c.run() })
}
