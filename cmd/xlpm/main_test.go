package main

import (
	"bytes"
	"crypto/ed25519"
	"crypto/rand"
	"encoding/hex"
	"encoding/json"
	"fmt"
	"io"
	"net/http"
	"net/http/httptest"
	"os"
	"path/filepath"
	"strconv"
	"strings"
	"testing"
)

// Used only by home/tools/test-xge-xlpm.py. The installed client has no
// origin or public-key override, even when these variables are present.
func TestXadminInterop(t *testing.T) {
	port := os.Getenv("XLPM_TEST_PORT")
	if port == "" {
		t.Skip("requires isolated XGE test site")
	}
	n, err := strconv.Atoi(port)
	if err != nil || n < 1 || n > 65535 {
		t.Fatal("invalid port")
	}
	before, key := origin, publicKey
	defer func() { origin = before; publicKey = key }()
	origin = fmt.Sprintf("http://127.0.0.1:%d/api/v1/xlpm/", n)
	publicKey = os.Getenv("XLPM_TEST_KEY")
	c := projectFixture(t)
	c.Source = ""
	c.Arg = "author.sample"
	c.Command = "add"
	c.run()
	c.Command = "verify"
	c.run()
	c.Command = "export"
	c.Out = c.Project + ".xlbundle"
	c.run()
	c.Cache += "2"
	c.From = c.Out
	c.Offline = true
	c.Locked = true
	c.Command = "restore"
	c.run()
	if os.Getenv("XLPM_TEST_NATIVE") == "1" {
		native := projectFixture(t)
		native.Source = ""
		native.Command = "add"
		native.Arg = "author.native"
		rejects(t, "--allow-native", func() { native.run() })
		native.Native = true
		native.run()
		native.Command = "review"
		native.Arg = ""
		rows := native.run().(map[string]any)["packages"].([]any)
		if len(rows) != 1 || rows[0].(map[string]any)["licenseEvidence"] != "declared-with-notice" {
			t.Fatal("expected license and C source evidence")
		}
	}
}

func rejects(t *testing.T, part string, fn func()) {
	t.Helper()
	defer func() {
		v := recover()
		if v == nil || !strings.Contains(fmt.Sprint(v), part) {
			t.Fatalf("expected %q, got %v", part, v)
		}
	}()
	fn()
}
func projectFixture(t *testing.T) Options {
	dir := t.TempDir()
	c := Options{Project: filepath.Join(dir, "工程.xlp"), Target: "win_x64", Cache: filepath.Join(dir, "cache"), SDK: filepath.Join(dir, "sdk"), Source: filepath.Join(dir, "packages")}
	atomic(c.Project, []byte("{\r\n  \"format\": \"xlang-project-1\", \"entry\":\"main.xl\", \"custom\":7\r\n}\r\n"))
	return c
}
func fixture(n, v string, deps ...Reference) []byte {
	pkg := map[string]any{"format": "xlang-package-1", "name": n, "version": v, "abiVersion": "1", "license": "MIT", "description": "示例", "targets": []string{"win_x64", "linux_x64"}, "artifact": map[string]any{"kind": "source", "xlSources": []string{"src/api.xl"}}}
	if len(deps) > 0 {
		pkg["dependencies"] = deps
	}
	return zipFiles(Files{manifest: pretty(pkg), "src/api.xl": []byte("export func answer() as int\n    return 42\nend\n")})
}
func TestOffline(t *testing.T) {
	c := projectFixture(t)
	dep := Reference{Name: "demo.math", Version: "1.0.0", ABI: "1"}
	a := fixture("demo.wave", "1.0.0", dep)
	b := fixture(dep.Name, dep.Version)
	atomic(filepath.Join(c.Source, "demo.wave-1.0.0.xlpkg"), a)
	atomic(filepath.Join(c.Source, "demo.math-1.0.0.xlpkg"), b)
	c.Command = "add"
	c.Arg = "demo.wave"
	c.Dry = true
	l := c.run().(Lock)
	if len(l.Targets[c.Target]) != 2 || exists(c.Project+".lock.json") {
		t.Fatal("incorrect dry run")
	}
	c.Dry = false
	c.run()
	if !bytes.Contains(read(c.Project), []byte("\"custom\":7")) {
		t.Fatal("custom field lost")
	}
	lock := read(c.Project + ".lock.json")
	c.Command = "verify"
	c.run()
	c.Command = "restore"
	c.Target = "android_arm64"
	rejects(t, "unsupported", func() { c.run() })
	if !bytes.Equal(lock, read(c.Project+".lock.json")) {
		t.Fatal("lock modified")
	}
	c.Command = "export"
	c.Target = "win_x64"
	c.Out = c.Project + ".xlbundle"
	c.run()
	c.Cache += "2"
	c.Offline = true
	c.Source = ""
	c.Command = "restore"
	c.Locked = true
	rejects(t, "supply --source", func() { c.run() })
	c.From = c.Out
	c.run()
	c.Command = "verify"
	c.From = ""
	c.run()
	dir := filepath.Join(filepath.Dir(c.Project), ".xlang", "pm", filepath.Base(c.Project), c.Target)
	atomic(filepath.Join(dir, "demo.wave", "src", "api.xl"), []byte("edited"))
	rejects(t, "changed package", func() { c.run() })
	c.Command = "restore"
	c.run()
	c.Command = "remove"
	c.Locked = false
	c.run()
	if exists(c.Project + ".lock.json") {
		t.Fatal("lock left behind")
	}
}

func TestIdePreview(t *testing.T) {
	c := projectFixture(t)
	c.Command = "add"
	c.Arg = "demo.wave"
	c.Preview = true
	c.Dry = true
	atomic(filepath.Join(c.Source, "demo.wave-1.0.0.xlpkg"), fixture(c.Arg, "1.0.0"))
	preview := c.run().(map[string]any)
	c.Expect = preview["fingerprint"].(string)
	c.Dry = false
	c.Preview = false
	original := read(c.Project)
	atomic(c.Project, append(original, ' '))
	rejects(t, "after preview", func() { c.run() })
	if exists(c.Project + ".lock.json") {
		t.Fatal("stale plan was applied")
	}
	atomic(c.Project, original)
	c.run()
	c.Command = "verify"
	c.Expect = ""
	c.Snapshot = c.Project + ".snapshot"
	atomic(c.Snapshot, original)
	rejects(t, "changed since snapshot", func() { c.run() })
	atomic(c.Snapshot, read(c.Project))
	c.run()
}
func TestAuthorConfirmation(t *testing.T) {
	base := t.TempDir()
	source := filepath.Join(base, "source")
	archive := filepath.Join(base, "demo.xlpkg")
	raw := fixture("demo.wave", "1.0.0")
	unpack(source, unzip(raw, maxBytes))
	pack := Options{Command: "pack", Arg: source, Out: archive, Dry: true, Preview: true}
	pack.Expect = pack.run().(map[string]any)["sha256"].(string)
	if exists(archive) {
		t.Fatal("preview wrote an archive")
	}
	pack.Dry, pack.Preview = false, false
	pack.run()
	atomic(filepath.Join(source, "src/api.xl"), []byte("println(123)\n"))
	rejects(t, "changed after preview", func() { pack.run() })
	if !bytes.Equal(read(archive), raw) {
		t.Fatal("pack replaced the confirmed archive")
	}
	t.Setenv("XLPM_TOKEN", "local-test-member")
	calls := make(chan string, 4)
	server := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		payload, err := io.ReadAll(r.Body)
		if err != nil || !bytes.Equal(payload, raw) || r.Method != "POST" ||
			r.Header.Get("Authorization") != "Bearer local-test-member" {
			t.Error("unexpected submission")
		}
		calls <- r.URL.RequestURI()
		json.NewEncoder(w).Encode(Response{Message: "pending"})
	}))
	defer server.Close()
	previous := origin
	defer func() { origin = previous }()
	origin = server.URL + "/"
	publish := Options{Command: "publish", Arg: archive, Submit: true, Dry: true, Preview: true}
	publish.Expect = publish.run().(map[string]any)["fingerprint"].(string)
	publish.Dry, publish.Preview = false, false
	atomic(archive, fixture("demo.wave", "1.0.1"))
	rejects(t, "changed after preview", func() { publish.run() })
	if len(calls) != 0 {
		t.Fatal("posted an unconfirmed archive")
	}
	atomic(archive, raw)
	if publish.run() != "pending" || len(calls) != 1 || <-calls != "/uploads?mode=submit" {
		t.Fatal("expected one review request")
	}
}

func TestInvalidArchives(t *testing.T) {
	for _, path := range []string{"../bad", "a/../b", "a\\b", "/foo", "COM1.txt", "a/CON", "abc.", "D:/data"} {
		if validPath(path) {
			t.Error(path)
		}
	}
	rejects(t, "invalid entry", func() { unzip(zipFiles(Files{"A.xl": nil, "a.xl": nil}), maxBytes) })
	rejects(t, "non-canonical", func() { unzip(append(fixture("demo.test", "1.2.3"), 1), maxBytes) })
	if !newer("1.10.0", "1.9.9") || !newer("1.0.0", "1.0.0-rc.1") || newer("1.0.0-rc.2", "1.0.0-rc.10") {
		t.Fatal("version order")
	}
}
func TestRegistry(t *testing.T) {
	key, secret, err := ed25519.GenerateKey(rand.Reader)
	must(err)
	before, previous := origin, publicKey
	defer func() { origin = before; publicKey = previous }()
	publicKey = hex.EncodeToString(key)
	raw := fixture("demo.wave", "1.0.0")
	digest := hash(raw)
	rec := Record{Name: "demo.wave", Version: "1.0.0", ABI: "1", ID: 1, Targets: "win_x64,linux_x64", Digest: digest, Signature: hex.EncodeToString(ed25519.Sign(secret, []byte(digest)))}
	blocked := false
	server := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		rows := []Record{}
		switch r.URL.Path {
		case "/catalog":
			rows = append(rows, rec)
		case "/revocations":
			if blocked {
				rows = append(rows, Record{Digest: digest})
			}
		case "/archive":
			w.Write(raw)
			return
		default:
			http.NotFound(w, r)
			return
		}
		var result Response
		result.Data.Key = publicKey
		result.Data.Items = rows
		json.NewEncoder(w).Encode(result)
	}))
	defer server.Close()
	origin = server.URL + "/"
	c := projectFixture(t)
	c.Source = ""
	c.Command = "add"
	c.Arg = "demo.wave"
	c.run()
	c.Command = "verify"
	c.run()
	rejects(t, "signature", func() { verifySignature(rec.Signature, hash([]byte("modified"))) })
	blocked = true
	c.sync()
	rejects(t, "quarantined", func() { c.run() })
}
func TestConflict(t *testing.T) {
	c := projectFixture(t)
	ref := Reference{Name: "demo.a", Version: "1.0.0", ABI: "1"}
	c.Command = "add"
	c.Arg = ref.Name
	path := filepath.Join(c.Source, "demo.a-1.0.0.xlpkg")
	atomic(path, fixture(ref.Name, ref.Version, ref))
	rejects(t, "cycle", func() { c.run() })
	atomic(path, fixture(ref.Name, ref.Version))
	c.run()
	ref.Version = "2.0.0"
	atomic(filepath.Join(c.Source, "demo.b-1.0.0.xlpkg"), fixture("demo.b", "1.0.0", ref))
	c.Arg = "demo.b"
	rejects(t, "conflicting", func() { c.run() })
	if _, e := os.Stat(c.Project + ".lock.json"); e != nil {
		t.Fatal(e)
	}
}
