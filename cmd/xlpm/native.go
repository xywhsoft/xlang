package main

import (
	"bytes"
	"encoding/json"
	"os"
	"path/filepath"
	"strings"
)

func header(n string) bool {
	switch strings.ToLower(filepath.Ext(n)) {
	case ".h", ".hpp", ".inl", ".inc":
		return true
	}
	return false
}
func notice(n string) bool {
	name := strings.ToUpper(filepath.Base(n))
	return strings.HasPrefix(name, "LICENSE") || strings.HasPrefix(name, "COPYING") || strings.HasPrefix(name, "NOTICE") || name == "VENDOR.MD"
}
func nativeFiles(p Package) []string {
	var names []string
	if len(p.Artifact.Groups) > 0 {
		var groups []struct{ Source string }
		parse(p.Artifact.Groups, &groups)
		for _, g := range groups {
			names = append(names, g.Source)
		}
	}
	for _, set := range [][]json.RawMessage{p.Links, p.Loads} {
		for _, item := range set {
			var name string
			parse(item, &name)
			require(validPath(name), "invalid native link %q", name)
			if strings.Contains(name, "/") || binaryFile(name) {
				names = append(names, name)
			}
		}
	}
	return names
}
func binaryFile(name string) bool {
	switch strings.ToLower(filepath.Ext(name)) {
	case ".a", ".lib", ".so", ".dll", ".obj", ".o", ".dylib":
		return true
	}
	return strings.Contains(name, ".so.")
}

func validateNative(p *Package, files Files) {
	if !p.native() {
		return
	}
	for _, dir := range p.Artifact.Includes {
		require(validPath(dir), "invalid include directory %s", dir)
	}
	// Host-only SDK manifests predate the targets field. Never infer that
	// system libraries from a Windows SDK are available on other platforms.
	winLib := false
	for _, raw := range p.Links {
		var name string
		parse(raw, &name)
		switch strings.ToLower(name) {
		case "user32", "gdi32", "kernel32", "shell32", "ole32", "ws2_32":
			winLib = true
		}
	}
	if winLib {
		require(len(p.Targets) == 0 || (len(p.Targets) == 1 && p.Targets[0] == "win_x64"), "Win32 libraries cannot be linked on other targets")
		p.Targets = []string{"win_x64"}
	}
	if len(p.Links)+len(p.Loads) > 0 || len(p.Native.Variants) > 2 {
		require(len(p.Targets) > 0, "linked packages require explicit targets")
	}
	matched := false
	for _, name := range nativeFiles(*p) {
		data, ok := files[name]
		require(validPath(name) && ok, "missing native file %s", name)
		if !binaryFile(name) {
			continue
		}
		require(len(p.Targets) == 1, "native binary %s requires a single platform", name)
		switch strings.ToLower(filepath.Ext(name)) {
		case ".dll", ".lib":
			require(p.Targets[0] == "win_x64", "Windows binary %s on %s", name, p.Targets[0])
		case ".so":
			require(p.Targets[0] != "win_x64", "ELF binary %s on Windows", name)
		}
		if p.Native.Digest != "" && hash(data) == p.Native.Digest {
			matched = true
		}
	}
	if p.Native.Digest != "" {
		require(matched, "no linked binary matches native.sha256 for %s", p.Name)
	}
}

// A set has no executable installer and no second package manifest. Each
// member is a self-contained canonical xlpkg accepted by the normal resolver.
func contract(p Package, files Files) string {
	api := map[string]string{}
	for _, n := range p.Artifact.XL {
		api[n] = hash(files[n])
	}
	return hash(pretty([]any{p.Name, p.Version, p.ABI, p.License, p.Dependencies, p.Artifact.XL, api}))
}
func validateSet(set Files) Package {
	var first Package
	signature := ""
	require(len(set) > 0 && len(set) <= len(targets)+1, "expected common or platform packages")
	for _, name := range sorted(set) {
		target := strings.TrimSuffix(name, ".xlpkg")
		require(name == target+".xlpkg" && (target == "common" || in(targets, target)), "invalid package set entry %s", name)
		files := unzip(set[name], maxBytes)
		pkg := inspect(files)
		require(len(pkg.Targets) > 0, "missing targets for %s", name)
		if target == "common" {
			require(pkg.Native.Platform == "" && len(pkg.Links)+len(pkg.Loads) == 0, "common package must be portable source")
		} else {
			require(len(pkg.Targets) == 1 && pkg.Targets[0] == target, "incorrect platform for %s", name)
		}
		current := contract(pkg, files)
		if signature == "" {
			first = pkg
			signature = current
		}
		require(signature == current, "platform package %s changes identity, public XL sources, license or dependencies", name)
	}
	return first
}
func selectArchive(raw []byte, target string) []byte {
	set := unzip(raw, maxBytes)
	p := validateSet(set)
	if b := set[target+".xlpkg"]; b != nil {
		return b
	}
	if b := set["common.xlpkg"]; b != nil && supports(inspect(unzip(b, maxBytes)).Targets, target) {
		return b
	}
	panic(p.Name + ": no implementation for " + target)
}
func (c Options) packSet() any {
	require(c.Arg != "" && strings.HasSuffix(c.Out, ".xlset"), "pack-set <folder> --out <file.xlset>")
	entries, e := os.ReadDir(c.Arg)
	must(e)
	members := Files{}
	digests := map[string]string{}
	total := 0
	for _, entry := range entries {
		key := entry.Name()
		if !entry.IsDir() || (key != "common" && !in(targets, key)) {
			continue
		}
		data := zipFiles(collect(filepath.Join(c.Arg, key), false))
		total += len(data)
		require(total <= maxBytes, "package set exceeds size limit")
		members[key+".xlpkg"] = data
		digests[key] = hash(data)
	}
	pkg := validateSet(members)
	raw := zipFiles(members)
	require(len(raw) <= maxBytes, "package set exceeds size limit")
	require(c.Expect == "" || c.Expect == hash(raw), "package set changed after preview")
	if !c.Dry {
		atomic(c.Out, raw)
	}
	return map[string]any{"archive": c.Out, "name": pkg.Name, "version": pkg.Version, "abiVersion": pkg.ABI, "sha256": hash(raw), "implementations": digests}
}

func isArchive(name string) bool {
	return strings.HasSuffix(name, ".xlset") || strings.HasSuffix(name, ".xlpkg")
}
func (c Options) readArchive(name string) []byte {
	raw := read(name)
	if strings.HasSuffix(name, ".xlset") {
		return selectArchive(raw, c.Target)
	}
	return raw
}

// Pin the whole set in addition to the selected member. A later restore
// must not reuse a cached common fallback ahead of a platform override.
func (s *solver) localArchive(r Reference) ([]byte, string) {
	key := r.Name + "@" + r.Version
	expected := s.sets[key]
	if expected != "" {
		b := s.contents[expected+".xlset"]
		if cache := s.cacheFile(expected) + ".set"; b == nil && exists(cache) {
			b = read(cache)
		}
		if b != nil {
			require(hash(b) == expected, "changed cached package set %s", key)
			return selectArchive(b, s.Target), expected
		}
	}
	require(s.Source != "" && s.Source != "sdk", "supply --source <folder> or an offline bundle for %s", r.Name)
	path := s.localFile(r.Name, r.Version)
	raw := read(path)
	if !strings.HasSuffix(path, ".xlset") {
		require(expected == "", "expected a platform package set for %s", key)
		return raw, ""
	}
	digest := hash(raw)
	require(expected == "" || digest == expected, "changed package set for %s", key)
	s.sets[key] = digest
	s.contents[digest+".xlset"] = raw
	return selectArchive(raw, s.Target), digest
}
func describe(files Files) map[string]any {
	p := inspect(files)
	notices, inputs := map[string]string{}, map[string]string{}
	for name, body := range files {
		if notice(name) && len(bytes.TrimSpace(body)) != 0 {
			notices[name] = hash(body)
		}
		if header(name) || binaryFile(name) || strings.HasSuffix(name, ".c") {
			inputs[name] = hash(body)
		}
	}
	license := "missing"
	if len(notices) > 0 {
		license = "notice-only"
	}
	if strings.TrimSpace(p.License) != "" {
		license = "declared"
	}
	if strings.TrimSpace(p.License) != "" && len(notices) > 0 {
		license = "declared-with-notice"
	}
	return map[string]any{"name": p.Name, "version": p.Version, "abiVersion": p.ABI, "native": p.native(), "targets": p.Targets, "license": p.License, "licenseEvidence": license, "notices": notices, "nativeFiles": inputs, "links": p.Links, "loadlibs": p.Loads, "dependencies": p.Dependencies, "apiSha256": contract(p, files), "manifestSha256": hash(files[manifest])}
}
func (c Options) inspectArchive() any {
	require(isArchive(c.Arg), "inspect <file.xlpkg|file.xlset>")
	raw := c.readArchive(c.Arg)
	files := unzip(raw, maxBytes)
	result := describe(files)
	pkg := inspect(files)
	require(supports(pkg.Targets, c.Target), "package unsupported on %s", c.Target)
	result["sha256"] = hash(raw)
	result["target"] = c.Target
	return result
}
func (c Options) review() any {
	c.Command = "verify"
	c.project()
	path := c.projectFile()
	var l Lock
	parse(read(path+".lock.json"), &l)
	rows := []any{}
	graph := l.Targets[c.Target]
	for _, n := range sorted(graph) {
		dir := filepath.Join(filepath.Dir(path), ".xlang/pm", filepath.Base(path), c.Target, n)
		files := collect(dir, true)
		require(hash(zipFiles(files)) == graph[n].Digest, "changed while inspecting %s", n)
		row := describe(files)
		row["sha256"] = graph[n].Digest
		row["source"] = graph[n].Source
		rows = append(rows, row)
	}
	return map[string]any{"target": c.Target, "packages": rows, "supportSha256": l.Support[c.Target], "status": "verified"}
}
