package main

import (
	"bytes"
	"crypto/ed25519"
	"crypto/rand"
	"encoding/hex"
	"encoding/json"
	"net/http"
	"net/http/httptest"
	"os"
	"os/exec"
	"path/filepath"
	"testing"
	"time"
)

func TestInterruptedInstall(t *testing.T) {
	c := projectFixture(t)
	c.Command = "add"
	c.Arg = "demo.wave"
	atomic(filepath.Join(c.Source, "demo.wave-1.0.0.xlpkg"), fixture(c.Arg, "1.0.0"))
	c.run()
	before, old := read(c.Project), read(c.Project+".lock.json")
	store := filepath.Join(filepath.Dir(c.Project), ".xlang", "pm", filepath.Base(c.Project))
	live, busy := filepath.Join(store, c.Target), store+".busy"
	mutex := acquire(store + ".mutex")
	rejects(t, "busy", func() { c.run() })
	mutex.Close()
	for _, completed := range []bool{false, true} {
		// Interrupt removal between the directory swap, lock removal and
		// final project write. The next restore must choose exactly one side.
		after := writeRefs(before, []Reference{})
		j := transaction{Format: "xlpm-install-1", Before: hash(before), After: hash(after), Old: old, Next: hash(nil), Targets: []string{c.Target}}
		atomic(filepath.Join(busy, "transaction.json"), pretty(j))
		must(os.Rename(live, filepath.Join(busy, c.Target+".before")))
		atomic(filepath.Join(live, ".xlpm"), []byte(lockVersion))
		must(os.Remove(c.Project + ".lock.json"))
		if completed {
			atomic(c.Project, after)
		}
		c.Command = "verify"
		rejects(t, "interrupted", func() { c.run() })
		c.Command = "restore"
		c.Offline = true
		c.run()
		if exists(busy) {
			t.Fatal("stale transaction")
		}
		if completed {
			if exists(c.Project+".lock.json") || !bytes.Equal(read(c.Project), after) {
				t.Fatal("completed removal was undone")
			}
		} else {
			if !bytes.Equal(old, read(c.Project+".lock.json")) || !bytes.Equal(before, read(c.Project)) {
				t.Fatal("rollback changed project")
			}
			c.Command = "verify"
			c.run()
		}
	}
}

func TestCancelDownload(t *testing.T) {
	if os.Getenv("XLPM_TEST_PREVIEW_CHILD") == "1" {
		origin = os.Getenv("XLPM_TEST_ORIGIN")
		publicKey = os.Getenv("XLPM_TEST_PUB")
		c := Options{Command: "add", Arg: "demo.wave", Project: "app.xlp", Target: "win_x64", Cache: "cache", Preview: true, Dry: true}
		c.run()
		return
	}
	key, secret, e := ed25519.GenerateKey(rand.Reader)
	must(e)
	raw := fixture("demo.wave", "1.0.0")
	digest := hash(raw)
	rec := Record{Name: "demo.wave", Version: "1.0.0", ABI: "1", ID: 1, Targets: "win_x64", Digest: digest, Signature: hex.EncodeToString(ed25519.Sign(secret, []byte(digest)))}
	started := make(chan struct{}, 1)
	stop := make(chan struct{})
	server := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		if r.URL.Path == "/index" {
			http.NotFound(w, r)
			return
		}
		if r.URL.Path == "/archive" {
			w.Write(raw[:10])
			w.(http.Flusher).Flush()
			started <- struct{}{}
			select {
			case <-r.Context().Done():
			case <-stop:
			}
			return
		}
		var result Response
		result.Data.Key = hex.EncodeToString(key)
		result.Data.Items = []Record{rec}
		json.NewEncoder(w).Encode(result)
	}))
	defer server.Close()
	defer close(stop)
	folder := t.TempDir()
	app := filepath.Join(folder, "app.xlp")
	original := []byte(`{"format":"xlang-project-1","entry":"main.xl"}`)
	atomic(app, original)
	cmd := exec.Command(os.Args[0], "-test.run=^TestCancelDownload$")
	cmd.Dir = folder
	cmd.Env = append(os.Environ(), "XLPM_TEST_PREVIEW_CHILD=1", "XLPM_TEST_ORIGIN="+server.URL+"/", "XLPM_TEST_PUB="+hex.EncodeToString(key))
	cmd.Stderr = os.Stderr
	must(cmd.Start())
	defer cmd.Process.Kill()
	select {
	case <-started:
	case <-time.After(25 * time.Second):
		t.Fatal("download not started")
	}
	must(cmd.Process.Kill())
	if cmd.Wait() == nil {
		t.Fatal("preview did not stop")
	}
	if !bytes.Equal(read(app), original) || exists(app+".lock.json") || exists(filepath.Join(folder, ".xlang")) || exists(filepath.Join(folder, "cache")) {
		t.Fatal("cancelled preview made changes")
	}
}
