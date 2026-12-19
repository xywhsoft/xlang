package main

import (
	"bytes"
	"os"
	"path/filepath"
	"testing"
)

func nativeFixture(t *testing.T, platform string) Files {
	t.Helper()
	files := unzip(fixture("demo.wave", "1.0.0"), maxBytes)
	var p map[string]any
	parse(files[manifest], &p)
	p["targets"] = targets
	if platform != "common" {
		p["targets"] = []string{platform}
		p["native"] = map[string]any{"platform": platform}
	}
	a := p["artifact"].(map[string]any)
	a["cSources"] = []string{"src/module.c"}
	a["includeDirs"] = []string{"include"}
	files[manifest] = pretty(p)
	files["src/module.c"] = []byte("/* " + platform + " */\nint native_answer(void){return 42;}\n")
	files["include/module.h"] = []byte("int native_answer(void);\n")
	files["LICENSE"] = []byte("test notice")
	return files
}

func TestNativeSet(t *testing.T) {
	c := projectFixture(t)
	dir := filepath.Dir(c.Project)
	source := filepath.Join(dir, "impl")
	for _, platform := range []string{"common", "linux_x64"} {
		unpack(filepath.Join(source, platform), nativeFixture(t, platform))
	}
	pack := Options{Command: "pack-set", Arg: source, Out: filepath.Join(dir, "demo.wave-1.0.0.xlset")}
	pack.run()
	set := read(pack.Out)
	pack.run()
	if !bytes.Equal(read(pack.Out), set) {
		t.Fatal("output is not reproducible")
	}
	c.Command = "add"
	c.Arg = pack.Out
	c.Source = ""
	c.Dry = true
	c.Preview = true
	preview := c.run().(map[string]any)
	changes := preview["nativeChanges"].([]map[string]string)
	if len(changes) != 1 || changes[0]["target"] != "win_x64" || changes[0]["name"] != "demo.wave" || changes[0]["license"] != "MIT" ||
		changes[0]["sha256"] != hash(selectArchive(set, "win_x64")) {
		t.Fatalf("incorrect native consent scope: %#v", changes)
	}
	c.Expect = preview["fingerprint"].(string)
	c.Dry = false
	c.Preview = false
	rejects(t, "--allow-native", func() { c.run() })
	c.Native = true
	c.run()
	c.Expect = ""
	c.Target = "linux_x64"
	c.Command = "restore"
	c.Arg = ""
	c.Offline = true
	must(os.Remove(pack.Out))
	c.Dry, c.Preview, c.Native = true, true, false
	changes = c.run().(map[string]any)["nativeChanges"].([]map[string]string)
	if len(changes) != 1 || changes[0]["target"] != "linux_x64" || changes[0]["sha256"] != hash(selectArchive(set, "linux_x64")) {
		t.Fatalf("already locked target requested approval again: %#v", changes)
	}
	c.Dry, c.Preview, c.Native = false, false, true
	l := c.run().(Lock)
	left, right := l.Targets["win_x64"]["demo.wave"], l.Targets["linux_x64"]["demo.wave"]
	if left.SetDigest != hash(set) || right.SetDigest != left.SetDigest || left.Digest == right.Digest {
		t.Fatal("lost set identity or reused fallback")
	}
	c.Command = "review"
	rows := c.run().(map[string]any)["packages"].([]any)
	if rows[0].(map[string]any)["licenseEvidence"] != "declared-with-notice" {
		t.Fatal("license evidence missing")
	}
	c.Command = "verify"
	c.run()
	atomic(filepath.Join(source, "linux_x64/src/api.xl"), []byte("println(0)\n"))
	rejects(t, "public XL sources", func() { pack.run() })
	rejects(t, "no implementation", func() {
		selectArchive(zipFiles(Files{"linux_x64.xlpkg": zipFiles(nativeFixture(t, "linux_x64"))}), "android_arm64")
	})
}

func TestSDKSupport(t *testing.T) {
	c := projectFixture(t)
	c.Command = "add"
	c.Source = "sdk"
	c.Arg = "demo.wave"
	root := filepath.Join(c.SDK, "toolchains", "packages", "common")
	unpack(filepath.Join(root, c.Arg), nativeFixture(t, "common"))
	header := filepath.Join(root, "_common", "abi.h")
	atomic(header, []byte("original"))
	c.run()
	c.Arg = ""
	c.Command = "export"
	c.Out = c.Project + ".xlbundle"
	c.run()
	atomic(header, []byte("changed SDK"))
	installed := filepath.Join(filepath.Dir(c.Project), ".xlang", "pm", filepath.Base(c.Project), c.Target, "_common", "abi.h")
	c.Command = "verify"
	c.run()
	atomic(installed, []byte("changed project"))
	rejects(t, "shared SDK headers", func() { c.run() })
	c.Command = "restore"
	c.Locked = true
	rejects(t, "shared SDK headers", func() { c.run() })
	c.From = c.Out
	c.Offline = true
	c.Cache += "empty"
	c.run()
	if string(read(installed)) != "original" {
		t.Fatal("bundle did not restore the pinned SDK headers")
	}
}

func TestNativeMetadata(t *testing.T) {
	files := nativeFixture(t, "linux_x64")
	var p map[string]any
	parse(files[manifest], &p)
	p["links"] = []string{"native/demo.so"}
	p["native"].(map[string]any)["sha256"] = hash([]byte("original"))
	files[manifest] = pretty(p)
	rejects(t, "missing native file", func() { inspect(files) })
	files["native/demo.so"] = []byte("changed")
	rejects(t, "native.sha256", func() { inspect(files) })
	p["links"] = []string{"user32"}
	files[manifest] = pretty(p)
	rejects(t, "Win32", func() { inspect(files) })
}
