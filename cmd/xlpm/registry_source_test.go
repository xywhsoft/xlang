package main

import "testing"

func TestPublicNativeSources(t *testing.T) {
	files := nativeFixture(t, "common")
	var m map[string]any
	parse(files[manifest], &m)
	a := m["artifact"].(map[string]any)
	delete(a, "includeDirs")
	delete(files, "include/module.h")
	check := func() {
		files[manifest] = pretty(m)
		checkRegistryPackage(inspect(files), files)
	}
	check()
	files["LICENSE"] = []byte(" \t\n")
	rejects(t, "license file", check)
	files["LICENSE"] = []byte("test notice")
	m["dependencies"] = []Reference{{Name: "demo.other", Version: "1.0.0", ABI: "1"}}
	rejects(t, "no external dependencies", check)
	delete(m, "dependencies")
	files["src/unlisted.c"] = []byte("int unlisted;")
	rejects(t, "unsupported public file", check)
	delete(files, "src/unlisted.c")
	files["lib/vendor.so"] = []byte("library")
	rejects(t, "unsupported public file", check)
	delete(files, "lib/vendor.so")
	m["native"] = map[string]any{"platform": "win_x64"}
	rejects(t, "unsupported public field", check)
	delete(m, "native")
	a["linkFlags"] = []string{"-ltest"}
	rejects(t, "unsupported public artifact", check)
}
