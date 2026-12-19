package main

import (
	"io/fs"
	"path/filepath"
	"strings"
)

// The shared headers are compiler inputs, outside the individual package
// directories. Capture them once for the graph and pin them in new locks.
func supportArchive(root string) []byte {
	files := Files{}
	for _, name := range []string{"_common", "xlang_extlib_error.h", "xlang_extlib_runtime.h"} {
		path := filepath.Join(root, name)
		if !exists(path) {
			continue
		}
		must(filepath.WalkDir(path, func(p string, d fs.DirEntry, err error) error {
			if err != nil {
				return err
			}
			if d.IsDir() {
				return nil
			}
			require(d.Type().IsRegular(), "invalid support file %s", p)
			n, e := filepath.Rel(root, p)
			must(e)
			files[filepath.ToSlash(n)] = read(p)
			return nil
		}))
	}
	return zipFiles(files)
}

func hasNative(g Graph) bool {
	for _, n := range g {
		if n.Native {
			return true
		}
	}
	return false
}
func (s *solver) bindSupport(store string, l *Lock, contents Files) {
	t := s.Target
	digest := l.Support[t]
	if !hasNative(s.graph) {
		require(!s.Locked || digest == "", "unexpected native support lock")
		delete(l.Support, t)
		return
	}
	if s.Locked && digest == "" {
		// Legacy locks did not pin shared headers. Preserve those installations
		// until the next normal restore upgrades their graph.
		return
	}
	var raw []byte
	if s.Command == "verify" || s.Command == "export" {
		raw = supportArchive(filepath.Join(store, t))
	} else if digest != "" && contents["support-"+digest+".xlpkg"] != nil {
		raw = contents["support-"+digest+".xlpkg"]
	} else {
		dir := filepath.Join(s.SDK, "toolchains/packages/common")
		if !exists(dir) {
			dir = filepath.Join(s.SDK, "extlibs")
		}
		raw = supportArchive(dir)
	}
	actual := hash(raw)
	if s.Locked {
		require(digest == actual, "shared SDK headers changed for %s; restore with matching SDK or bundle", t)
	}
	for name := range unzip(raw, maxBytes) {
		require(strings.HasPrefix(name, "_common/") || name == "xlang_extlib_error.h" || name == "xlang_extlib_runtime.h", "invalid support path: %s", name)
	}
	if l.Support == nil {
		l.Support = map[string]string{}
	}
	l.Support[t] = actual
	contents["support-"+actual+".xlpkg"] = raw
}
