package main

import (
	"bytes"
	"encoding/json"
	"fmt"
	"os"
	"path/filepath"
	"strings"
)

type Node struct {
	Signer      string `json:"signer,omitempty"`
	Certificate string `json:"certificate,omitempty"`
	Reference
	Digest    string      `json:"sha256"`
	SetDigest string      `json:"setSha256,omitempty"`
	ID        int         `json:"id,omitempty"`
	Signature string      `json:"signature,omitempty"`
	Depends   []Reference `json:"dependencies,omitempty"`
	Native    bool        `json:"native,omitempty"`
	Bytes     int         `json:"bytes"`
}
type Graph map[string]Node
type Lock struct {
	Format  string            `json:"format"`
	Inputs  string            `json:"inputs"`
	Targets map[string]Graph  `json:"targets"`
	Support map[string]string `json:"supportSha256,omitempty"`
}

const lockVersion = "xlpm-lock-1"

type solver struct {
	Options
	old, graph Graph
	chains     map[string]string
	contents   Files
	active     map[string]bool
	singleton  map[string]string
	sets       map[string]string
	changes    []map[string]string
}

func (c Options) sdkRoot(name string) string {
	checkID(name)
	dirs := []string{filepath.Join(c.SDK, "toolchains", "targets", c.Target, "extlibs"), filepath.Join(c.SDK, "toolchains", "packages", "common")}
	if c.Target == "win_x64" && filepath.Ext(os.Args[0]) == ".exe" || c.Target == "linux_x64" && filepath.Ext(os.Args[0]) != ".exe" {
		dirs = append(dirs, filepath.Join(c.SDK, "extlibs"))
	}
	for _, d := range dirs {
		if exists(filepath.Join(d, name, manifest)) {
			return filepath.Join(d, name)
		}
	}
	return ""
}
func (c Options) cacheFile(h string) string {
	require(len(h) == 64 && strings.Trim(h, "0123456789abcdef") == "", "invalid content digest")
	return filepath.Join(c.Cache, "objects", h+".xlpkg")
}
func (s *solver) load(r Reference, previous Node) (Node, []byte) {
	var raw []byte
	src := r.Source
	if src == "" {
		src = "xlang-official"
	}
	node := Node{}
	locked := previous.Name != "" && previous.Version == r.Version && previous.Source == src
	if locked {
		node = previous
		if b := s.contents[node.Digest+".xlpkg"]; b != nil {
			raw = b
		} else if exists(s.cacheFile(node.Digest)) {
			raw = read(s.cacheFile(node.Digest))
		}
	}
	if raw == nil {
		switch src {
		case "sdk":
			root := s.sdkRoot(r.Name)
			require(root != "", "SDK has no %s for %s", r.Name, s.Target)
			raw = zipFiles(collect(root, true))
		case "local":
			raw, node.SetDigest = s.localArchive(r)
		case "xlang-official":
			require(!s.Offline || s.Mirror != "", "offline cache miss: %s", r.Name)
			if !locked {
				opt := s.Options
				opt.Source = "xlang-official"
				m := opt.choose(r.Name, r.Version)
				node.ID = m.ID
				node.Digest = m.Digest
				node.Signature = m.Signature
				node.Signer, node.Certificate = m.Signer, m.Certificate
			}
			raw = s.fetch(node.ID)
		default:
			panic(fmt.Errorf("unknown package source %q", src))
		}
	}
	require(node.Digest == "" || hash(raw) == node.Digest, "checksum mismatch for %s", r.Name)
	node.Digest = hash(raw)
	if src == "xlang-official" {
		verifyRelease(node.Signature, node.Digest, node.Signer, node.Certificate)
		s.allowed(node.Digest)
	}
	return node, raw
}
func (s *solver) visit(r Reference, chain string) {
	checkRef(r)
	s.policy.checkSource(r.Name, r.Source)
	name := r.Name
	path := chain + " -> " + name
	require(!s.active[name], "dependency cycle: %s", path)
	if n, found := s.graph[name]; found {
		if n.Version != r.Version || n.ABI != r.ABI || n.Source != r.Source {
			panic(resolutionConflict(fmt.Sprintf("conflicting dependencies: %s needs %s#abi%s from %s, %s selected %s#abi%s from %s", path, r.Version, r.ABI, r.Source, s.chains[name], n.Version, n.ABI, n.Source)))
		}
		return
	}
	require(len(s.graph) < 256 && len(s.active) < 64, "dependency graph too large")
	s.active[name] = true
	defer delete(s.active, name)
	previous := s.old[name]
	node, raw := s.load(r, previous)
	files := unzip(raw, maxBytes)
	pkg := inspect(files)
	if r.Source == "local" && pkg.native() {
		require(len(pkg.Targets) > 0, "%s: native archive requires explicit targets", path)
	}
	if r.Source == "xlang-official" {
		checkRegistryPackage(pkg, files)
	}
	require(pkg.Name == name && pkg.Version == r.Version && pkg.ABI == r.ABI, "%s: identity or ABI mismatch", path)
	require(supports(pkg.Targets, s.Target), "%s unsupported on %s", path, s.Target)
	if pkg.Native.Singleton && pkg.Native.LoadName != "" {
		key := strings.ToLower(pkg.Native.LoadName)
		require(s.singleton[key] == "", "native singleton conflict %s and %s", s.singleton[key], path)
		s.singleton[key] = path
	}
	node.Reference = r
	node.Targets = pkg.Targets
	node.Native = pkg.native()
	require(!s.policy.DenyNative || !node.Native || node.Source == "sdk", "source policy denies native package %s", name)
	node.Bytes = len(raw)
	node.Depends = pkg.Dependencies
	if node.Native && node.Source != "sdk" && node.Digest != previous.Digest {
		require(s.Native || s.Dry, "%s contains native code. Review with --dry-run and explicitly pass --allow-native", path)
		if s.Preview {
			s.changes = append(s.changes, map[string]string{
				"target": s.Target, "name": name, "version": node.Version, "source": node.Source,
				"sha256": node.Digest, "license": strings.Join(strings.Fields(pkg.License), " "),
			})
		}
	}
	if s.Locked {
		require(bytes.Equal(pretty(previous), pretty(node)), "%s would change locked package", path)
	}
	s.graph[name] = node
	s.chains[name] = path
	s.contents[node.Digest+".xlpkg"] = raw
	for _, dep := range pkg.Dependencies {
		dep.Source = r.Source
		if r.Source != "sdk" && (s.old[dep.Name].Source == "sdk" || s.old[dep.Name].Name == "" && !strings.Contains(dep.Name, ".") && s.sdkRoot(dep.Name) != "") {
			dep.Source = "sdk"
		}
		s.visit(dep, path)
	}
}
func (c Options) localFile(n, v string) string {
	if isArchive(c.Source) {
		pkg := inspect(unzip(c.readArchive(c.Source), maxBytes))
		if pkg.Name == n && pkg.Version == v {
			return c.Source
		}
		c.Source = filepath.Dir(c.Source)
	}
	base := filepath.Join(c.Source, n+"-"+v)
	path := base + ".xlpkg"
	if exists(base + ".xlset") {
		require(!exists(path), "ambiguous release %s: both .xlpkg and .xlset", base)
		return base + ".xlset"
	}
	require(exists(path), "package file not found: %s", path)
	return path
}
func (c Options) find(spec string) Reference {
	if isArchive(spec) {
		c.Source = spec
		spec = ""
	}
	name, version := "", ""
	if spec != "" {
		name, version = parts(spec)
	}
	var pkg Package
	src := c.Source
	if src == "" {
		src = "xlang-official"
	}
	switch src {
	case "sdk":
		root := c.sdkRoot(name)
		require(root != "", "no SDK implementation for %s on %s", name, c.Target)
		parse(read(filepath.Join(root, manifest)), &pkg)
	case "xlang-official":
		c.policy.checkSource(name, src)
		m := c.choose(name, version)
		return Reference{Name: m.Name, Version: m.Version, ABI: m.ABI, Source: src}
	default:
		if !isArchive(src) {
			entries, e := os.ReadDir(src)
			must(e)
			for _, item := range entries {
				file := item.Name()
				if strings.HasPrefix(file, name+"-") && isArchive(file) {
					v := strings.TrimSuffix(strings.TrimPrefix(file, name+"-"), filepath.Ext(file))
					if verRE.MatchString(v) && accepts(version, v, c.Pre) && (pkg.Version == "" || newer(v, pkg.Version)) {
						candidate := inspect(unzip(c.readArchive(filepath.Join(src, file)), maxBytes))
						require(candidate.Name == name && candidate.Version == v, "local identity mismatch: %s", file)
						if supports(candidate.Targets, c.Target) {
							pkg.Version = v
						}
					}
				}
			}
			require(pkg.Version != "", "local package %s not found", name)
			src = c.localFile(name, pkg.Version)
		}
		pkg = inspect(unzip(c.readArchive(src), maxBytes))
		src = "local"
	}
	require((name == "" || pkg.Name == name) && (version == "" || accepts(version, pkg.Version, c.Pre)), "package does not match %s", spec)
	return Reference{Name: pkg.Name, Version: pkg.Version, ABI: pkg.ABI, Source: src}
}

// Preserve the user's other fields, order, comments in strings and existing indentation.
func writeRefs(raw []byte, refs []Reference) []byte {
	bom := bytes.HasPrefix(raw, []byte{239, 187, 191})
	offset := 0
	if bom {
		offset = 3
	}
	d := json.NewDecoder(bytes.NewReader(raw[offset:]))
	_, e := d.Token()
	must(e)
	start, end := -1, 0
	for d.More() {
		k, e := d.Token()
		must(e)
		var value json.RawMessage
		must(d.Decode(&value))
		if k == "packageReferences" {
			require(start < 0, "duplicate packageReferences")
			end = offset + int(d.InputOffset())
			start = end - len(value)
		}
	}
	insert := bytes.TrimSpace(pretty(refs))
	if start < 0 {
		end = bytes.LastIndexByte(raw, '}')
		require(end > 0, "invalid project")
		start = len(bytes.TrimRight(raw[:end], " \t\r\n"))
		end = start
		insert = append([]byte(",\n  \"packageReferences\": "), insert...)
	}
	if bytes.Contains(raw, []byte("\r\n")) {
		insert = bytes.ReplaceAll(insert, []byte("\n"), []byte("\r\n"))
	}
	out := append([]byte{}, raw[:start]...)
	out = append(out, insert...)
	return append(out, raw[end:]...)
}
func optional(p string) []byte {
	if !exists(p) {
		return nil
	}
	return read(p)
}
func (c Options) projectFile() string {
	if c.Project == "" {
		list, e := filepath.Glob("*.xlp")
		must(e)
		require(len(list) == 1, "expected one project; use --project <file.xlp>")
		c.Project = list[0]
	}
	require(strings.EqualFold(filepath.Ext(c.Project), ".xlp"), "expected .xlp project")
	project, e := filepath.Abs(c.Project)
	must(e)
	return project
}
func (c Options) project() any {
	file := c.projectFile()
	dir := filepath.Dir(file)
	store := filepath.Join(dir, ".xlang", "pm", filepath.Base(file))
	pending := exists(store + ".busy")
	if pending && c.Command != "list" && c.Command != "explain" {
		require(c.Command == "restore", "package transaction interrupted or busy; run xl pm restore")
		if !c.Dry {
			safeRoot(store)
			func() {
				defer acquire(store + ".mutex").Close()
				if exists(store + ".busy") {
					settle(store, file)
				}
			}()
		}
	}
	raw := read(file)
	var proj struct {
		Format            string
		PackageReferences []Reference
	}
	parse(raw, &proj)
	require(proj.Format == "xlang-project-1", "unsupported project format")
	if c.Snapshot != "" {
		var captured struct{ PackageReferences []Reference }
		parse(read(c.Snapshot), &captured)
		require(bytes.Equal(pretty(captured.PackageReferences), pretty(proj.PackageReferences)), "project dependencies changed since snapshot; reload project")
	}
	refs := proj.PackageReferences
	if refs == nil {
		refs = []Reference{}
	}
	lockPath := file + ".lock.json"
	old := optional(lockPath)
	l := Lock{Format: lockVersion, Targets: map[string]Graph{}}
	if pending && c.Command == "restore" && !c.Dry && len(refs) == 0 && old == nil {
		return l
	}
	if old != nil {
		parse(old, &l)
		require(l.Format == lockVersion && l.Targets != nil, "invalid project lock")
	}
	if c.Command == "list" || c.Command == "explain" {
		if c.Arg != "" {
			n, ok := l.Targets[c.Target][c.Arg]
			require(ok, "not locked for %s: %s", c.Target, c.Arg)
			return n
		}
		return l
	}
	if c.Command == "outdated" {
		changes := map[string]string{}
		for _, r := range refs {
			f := c
			if r.Source == "sdk" {
				f.Source = "sdk"
			}
			if r.Source == "local" && c.Source == "" {
				continue
			}
			spec := r.Name
			if ranged(r.Version) {
				spec += "@" + r.Version
			}
			if r.Source == "xlang-official" {
				f.Source = r.Source
			}
			v := f.find(spec)
			current := l.Targets[c.Target][r.Name].Version
			if current != "" && newer(v.Version, current) && r.ABI == v.ABI {
				changes[r.Name] = v.Version
			}
		}
		return changes
	}
	if c.Command == "verify" || c.Command == "export" {
		c.Locked = true
		c.Offline = true
	}
	if c.Locked {
		require(c.Command == "verify" || c.Command == "export" || c.Command == "restore", "--locked requires restore")
		require(old != nil && l.Inputs == hash(pretty(refs)) && l.Targets[c.Target] != nil, "run xl pm restore --project %q --target %s", file, c.Target)
	}
	edit := c.Command == "add" || c.Command == "remove" || c.Command == "update"
	if edit {
		require(c.Arg != "" && !c.Locked, "specify a package")
		var r Reference
		if c.Command != "remove" {
			if isArchive(c.Arg) {
				c.Source = c.Arg
			}
			if c.Command == "update" && c.Source == "" {
				n, _ := parts(c.Arg)
				for _, v := range refs {
					if v.Name == n {
						if v.Source == "sdk" {
							c.Source = "sdk"
						}
						require(v.Source != "local", "update a local package with --source")
					}
				}
			}
			spec := c.Arg
			if !isArchive(spec) && c.Command == "update" && !strings.Contains(spec, "@") {
				for _, oldRef := range refs {
					if oldRef.Name == spec && ranged(oldRef.Version) {
						spec += "@" + oldRef.Version
						break
					}
				}
			}
			r = c.find(spec)
			if !isArchive(spec) {
				_, v := parts(spec)
				if ranged(v) {
					r.Version = v
				}
			}
		} else {
			r.Name = c.Arg
		}
		found := false
		for i, v := range refs {
			if v.Name == r.Name {
				found = true
				if c.Command == "remove" {
					refs = append(refs[:i], refs[i+1:]...)
				} else {
					r.Targets = v.Targets
					refs[i] = r
				}
				break
			}
		}
		if !found {
			require(c.Command == "add", "%s is not a direct dependency", r.Name)
			refs = append(refs, r)
		}
	}
	seen := map[string]bool{}
	for i, r := range refs {
		checkRequest(r)
		require(!seen[strings.ToLower(r.Name)], "duplicate reference %s", r.Name)
		seen[strings.ToLower(r.Name)] = true
		if r.Source == "" {
			refs[i].Source = "xlang-official"
		}
	}
	contents := Files{}
	if c.From != "" {
		contents = unzip(read(c.From), maxBytes)
		require(c.Locked && bytes.Equal(contents["lock.json"], old), "offline bundle requires matching --locked project")
		delete(contents, "lock.json")
	}
	if !c.Locked && l.Targets[c.Target] == nil {
		l.Targets[c.Target] = Graph{}
		// One portable source archive may satisfy multiple target graphs. A
		// target-specific SDK module must always be resolved in its own SDK.
		for _, other := range sorted(l.Targets) {
			for name, n := range l.Targets[other] {
				if n.Source != "sdk" && n.SetDigest == "" && supports(n.Targets, c.Target) {
					l.Targets[c.Target][name] = n
				}
			}
		}
	}
	if !edit && !c.Locked {
		require(len(refs) > 0 || old != nil, "project has no package references")
	}
	if (!c.Offline || c.Mirror != "" && c.Command == "restore") && !c.Dry {
		for _, r := range refs {
			if r.Source == "xlang-official" {
				c.sync()
				break
			}
		}
	}
	if c.Command == "verify" {
		c.verify(store, l.Targets[c.Target], dir, contents)
	}
	l.Inputs = hash(pretty(refs))
	sets := map[string]string{}
	for _, g := range l.Targets {
		for _, n := range g {
			if n.SetDigest == "" {
				continue
			}
			key := n.Name + "@" + n.Version
			require(n.Source == "local" && (sets[key] == "" || sets[key] == n.SetDigest), "inconsistent package set %s", key)
			c.cacheFile(n.SetDigest)
			sets[key] = n.SetDigest
		}
	}
	changes := []map[string]string{}
	for _, t := range sorted(l.Targets) {
		validateTargets([]string{t})
		if c.Locked && t != c.Target && c.Command != "export" {
			continue
		}
		s := solver{Options: c, old: l.Targets[t], graph: Graph{}, contents: contents, active: map[string]bool{}, singleton: map[string]string{}}
		s.Target = t
		s.sets = sets
		s.resolve(refs)
		if c.Locked {
			require(bytes.Equal(pretty(s.graph), pretty(l.Targets[t])), "unexpected entries in lock")
		}
		l.Targets[t] = s.graph
		changes = append(changes, s.changes...)
		s.bindSupport(store, &l, contents)
		for name := range s.graph {
			require(!exists(filepath.Join(dir, name, manifest)), "project folder shadows locked package: %s", name)
		}
	}
	if c.Command == "verify" {
		return nil
	}
	if c.Command == "export" {
		require(strings.HasSuffix(c.Out, ".xlbundle"), "specify --out file.xlbundle")
		contents["lock.json"] = old
		b := zipFiles(contents)
		require(len(b) <= maxBytes, "bundle exceeds size limit")
		if !c.Dry {
			atomic(c.Out, b)
		}
		return c.Out
	}
	// Bind confirmation to the original project and lock, the target, and all
	// resolved bytes. An edit or a newer release requires a fresh preview.
	if c.Preview || c.Expect != "" {
		digest := hash(pretty([]any{file, c.Command, c.Target, hash(raw), hash(old), refs, l}))
		require(c.Expect == "" || digest == c.Expect, "project, lock or resolved packages changed after preview")
		if c.Preview {
			return map[string]any{"fingerprint": digest, "direct": refs, "lock": l, "nativeChanges": changes}
		}
	}
	if c.Dry {
		return l
	}
	newProject := raw
	if edit {
		newProject = writeRefs(raw, refs)
	}
	next := pretty(l)
	if c.Locked {
		next = old
	}
	if len(refs) == 0 && edit {
		next = nil
	}
	c.install(store, l, contents, file, raw, newProject, old, next)
	return l
}

func safeRoot(dir string) {
	for _, d := range []string{dir, filepath.Dir(dir), filepath.Dir(filepath.Dir(dir))} {
		if info, e := os.Lstat(d); e == nil {
			require(info.IsDir() && info.Mode()&os.ModeSymlink == 0, "invalid package directory %s", d)
		} else {
			require(os.IsNotExist(e), "cannot access %s", d)
		}
	}
}
func (c Options) verify(store string, g Graph, dir string, contents Files) {
	safeRoot(store)
	folder := filepath.Join(store, c.Target)
	checkManaged(folder)
	entries, e := os.ReadDir(folder)
	must(e)
	for _, item := range entries {
		name := item.Name()
		_, locked := g[name]
		require(item.Type()&os.ModeSymlink == 0 && (locked || name == "_common" || name == "xlang_extlib_error.h" || name == "xlang_extlib_runtime.h" || name == ".xlpm"), "unexpected package entry %s", name)
	}
	require(exists(folder) && !exists(store+".busy"), "dependencies missing or busy, run xl pm restore")
	for _, name := range sorted(g) {
		n := g[name]
		checkRef(n.Reference)
		require(n.Name == name, "invalid package lock")
		if n.Source == "xlang-official" {
			verifyRelease(n.Signature, n.Digest, n.Signer, n.Certificate)
			c.allowed(n.Digest)
		}
		require(!exists(filepath.Join(dir, name, manifest)), "project folder shadows locked package: %s", name)
		items := collect(filepath.Join(folder, name), true)
		b := zipFiles(items)
		require(hash(b) == n.Digest, "changed package %s; run xl pm restore --locked", name)
		contents[n.Digest+".xlpkg"] = b
		p := inspect(items)
		require(p.Name == name && p.Version == n.Version && p.ABI == n.ABI && supports(p.Targets, c.Target), "locked identity mismatch %s", name)
	}
}
func checkManaged(dir string) {
	info, err := os.Lstat(dir)
	require(err == nil && info.IsDir() && bytes.Equal(optional(filepath.Join(dir, ".xlpm")), []byte(lockVersion)), "not an xlpm directory: %s; run xl pm restore --locked", dir)
}
func (c Options) install(store string, l Lock, contents Files, file string, before, after, old, next []byte) {
	safeRoot(store)
	parent := filepath.Dir(store)
	must(os.MkdirAll(parent, 0755))
	defer acquire(store + ".mutex").Close()
	require(!exists(store+".busy"), "package transaction interrupted; run xl pm restore")
	require(bytes.Equal(read(file), before) && bytes.Equal(optional(file+".lock.json"), old), "project changed, retry")
	stage, e := os.MkdirTemp(parent, ".install-")
	must(e)
	defer os.RemoveAll(stage)
	for t, g := range l.Targets {
		if c.Locked && t != c.Target {
			continue
		}
		folder := filepath.Join(stage, t)
		must(os.Mkdir(folder, 0755))
		atomic(filepath.Join(folder, ".xlpm"), []byte(lockVersion))
		for _, name := range sorted(g) {
			n := g[name]
			b := contents[n.Digest+".xlpkg"]
			require(hash(b) == n.Digest, "invalid staged object")
			if cache := c.cacheFile(n.Digest); !exists(cache) {
				atomic(cache, b)
			}
			if n.SetDigest != "" {
				if raw, ok := contents[n.SetDigest+".xlset"]; ok {
					require(hash(raw) == n.SetDigest, "invalid staged package set")
					if cache := c.cacheFile(n.SetDigest) + ".set"; !exists(cache) {
						atomic(cache, raw)
					}
				}
			}
			unpack(filepath.Join(folder, name), unzip(b, maxBytes))
		}
		if digest := l.Support[t]; digest != "" {
			raw := contents["support-"+digest+".xlpkg"]
			require(hash(raw) == digest, "invalid staged support files")
			unpack(folder, unzip(raw, maxBytes))
		} else if c.Locked && hasNative(g) {
			base := filepath.Join(c.SDK, "toolchains/packages/common")
			if !exists(base) {
				base = filepath.Join(c.SDK, "extlibs")
			}
			unpack(folder, unzip(supportArchive(base), maxBytes))
		}
	}
	require(bytes.Equal(read(file), before) && bytes.Equal(optional(file+".lock.json"), old), "concurrent project edit")
	must(os.MkdirAll(store, 0755))
	journal := transaction{Format: "xlpm-install-1", Before: hash(before), After: hash(after), Old: old, Next: hash(next)}
	for _, t := range sorted(l.Targets) {
		if !c.Locked || t == c.Target {
			journal.Targets = append(journal.Targets, t)
		}
	}
	atomic(filepath.Join(stage, "transaction.json"), pretty(journal))
	busy := store + ".busy"
	must(os.Rename(stage, busy))
	defer settle(store, file)
	for _, t := range journal.Targets {
		target := filepath.Join(store, t)
		if exists(target) {
			checkManaged(target)
			must(os.Rename(target, filepath.Join(busy, t+".before")))
		}
		must(os.Rename(filepath.Join(busy, t), target))
	}
	require(bytes.Equal(read(file), before) && bytes.Equal(optional(file+".lock.json"), old), "concurrent project edit")
	if !bytes.Equal(old, next) {
		replaceLock(file, next)
	}
	if !bytes.Equal(before, after) {
		require(bytes.Equal(read(file), before), "concurrent project edit")
		atomic(file, after)
	}
}
