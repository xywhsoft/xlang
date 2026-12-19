// xlpm is the on-demand package client shipped alongside xl. It never loads package code.
package main

import (
	"archive/zip"
	"bytes"
	"crypto/sha256"
	"encoding/hex"
	"encoding/json"
	"fmt"
	"hash/crc32"
	"io"
	"io/fs"
	"os"
	"path/filepath"
	"regexp"
	"sort"
	"strings"
	"unicode/utf8"
)

const manifest = "xlang.package.json"
const maxBytes = 64 << 20
const maxFiles = 4096

var idRE = regexp.MustCompile(`^[a-zA-Z_][a-zA-Z_0-9]*([.-][a-zA-Z_][a-zA-Z_0-9]*)*$`)
var verRE = regexp.MustCompile(`^(0|[1-9][0-9]{0,8})\.(0|[1-9][0-9]{0,8})\.(0|[1-9][0-9]{0,8})(-[0-9A-Za-z-]+(\.[0-9A-Za-z-]+)*)?$`)
var legacyRE = regexp.MustCompile(`^[0-9]{1,10}$`)
var partRE = regexp.MustCompile(`^[A-Za-z0-9_][a-zA-Z0-9_+.-]*$`)
var abiRE = regexp.MustCompile(`^[0-9]{1,8}$`)
var targets = []string{"win_x64", "linux_x64", "android_arm64"}

type Reference struct {
	Name    string   `json:"name"`
	Version string   `json:"version"`
	ABI     string   `json:"abiVersion"`
	Source  string   `json:"source,omitempty"`
	Targets []string `json:"targets,omitempty"`
}
type Package struct {
	Format string `json:"format"`
	Reference
	Dependencies []Reference `json:"dependencies,omitempty"`
	License      string      `json:"license,omitempty"`
	Description  string      `json:"description,omitempty"`
	Files        []string    `json:"files,omitempty"`
	Artifact     struct {
		Kind     string          `json:"kind"`
		XL       []string        `json:"xlSources"`
		C        []string        `json:"cSources,omitempty"`
		Includes []string        `json:"includeDirs,omitempty"`
		Groups   json.RawMessage `json:"cSourceGroups,omitempty"`
	} `json:"artifact"`
	Native struct {
		Platform  string          `json:"platform"`
		Linkage   string          `json:"linkage"`
		Digest    string          `json:"sha256"`
		LoadName  string          `json:"loadName"`
		Singleton bool            `json:"singleton"`
		Variants  json.RawMessage `json:"variants"`
	} `json:"native"`
	Links []json.RawMessage `json:"links"`
	Loads []json.RawMessage `json:"loadlibs"`
}
type Files map[string][]byte

func require(ok bool, format string, a ...any) {
	if !ok {
		panic(fmt.Errorf(format, a...))
	}
}
func must(e error) {
	if e != nil {
		panic(e)
	}
}
func hash(b []byte) string  { h := sha256.Sum256(b); return hex.EncodeToString(h[:]) }
func pretty(v any) []byte   { b, e := json.MarshalIndent(v, "", "  "); must(e); return append(b, '\n') }
func parse(b []byte, v any) { must(json.Unmarshal(bytes.TrimPrefix(b, []byte{239, 187, 191}), v)) }
func read(path string) []byte {
	f, e := os.Open(path)
	must(e)
	defer f.Close()
	return bounded(f, maxBytes)
}
func bounded(r io.Reader, limit int64) []byte {
	b, e := io.ReadAll(io.LimitReader(r, limit+1))
	must(e)
	require(int64(len(b)) <= limit, "file exceeds limit")
	return b
}
func exists(p string) bool { _, e := os.Stat(p); return e == nil }
func checkID(name string) {
	require(len(name) <= 96 && idRE.MatchString(name) && validPath(name), "invalid package name %q", name)
}
func checkRef(r Reference) {
	checkID(r.Name)
	require(len(r.Version) < 64 && (verRE.MatchString(r.Version) || legacyRE.MatchString(r.Version)) && abiRE.MatchString(r.ABI), "invalid version or ABI for %s", r.Name)
	validateTargets(r.Targets)
}
func validateTargets(t []string) {
	seen := map[string]bool{}
	for _, v := range t {
		require(in(targets, v) && !seen[v], "invalid or duplicate target %s", v)
		seen[v] = true
	}
}
func validPath(name string) bool {
	if !fs.ValidPath(name) || len(name) > 236 {
		return false
	}
	for _, s := range strings.Split(name, "/") {
		if !partRE.MatchString(s) || strings.HasSuffix(s, ".") || !filepath.IsLocal(s) {
			return false
		}
		stem := strings.ToUpper(strings.Split(s, ".")[0])
		if stem == "CON" || stem == "NUL" || stem == "AUX" || stem == "PRN" || len(stem) == 4 && (strings.HasPrefix(stem, "COM") || strings.HasPrefix(stem, "LPT")) && stem[3] >= '0' && stem[3] <= '9' {
			return false
		}
	}
	return true
}
func in(s []string, x string) bool {
	for _, v := range s {
		if x == v {
			return true
		}
	}
	return false
}
func supports(s []string, x string) bool { return len(s) == 0 || in(s, x) }
func (p Package) native() bool {
	return len(p.Artifact.C)+len(p.Links)+len(p.Loads) > 0 || len(p.Artifact.Groups) > 2 || len(p.Native.Variants) > 2 || p.Native.Platform != ""
}
func inspect(files Files) Package {
	var p Package
	parse(files[manifest], &p)
	require(p.Format == "xlang-package-1" && p.Artifact.Kind == "source" && (len(p.Artifact.XL) > 0 || strings.HasPrefix(p.Name, "_")), "invalid source manifest")
	checkRef(p.Reference)
	require(!strings.HasPrefix(p.Name, "_common") && p.Source == "", "reserved package or source remapping")
	seen := map[string]bool{}
	for _, dep := range p.Dependencies {
		checkRef(dep)
		require(!seen[dep.Name] && dep.Source == "" && len(dep.Targets) == 0, "duplicate or redirected dependency %s", dep.Name)
		seen[dep.Name] = true
	}
	for _, n := range append(append([]string{}, p.Artifact.XL...), p.Artifact.C...) {
		_, found := files[n]
		require(found && validPath(n), "undeclared or missing file %s", n)
	}
	for _, n := range p.Artifact.XL {
		require(strings.HasSuffix(n, ".xl") && utf8.Valid(files[n]) && !bytes.Contains(files[n], []byte{0}), "invalid source %s", n)
	}
	if p.Native.Platform != "" {
		validateTargets([]string{p.Native.Platform})
		require(supports(p.Targets, p.Native.Platform), "contradictory native target")
		p.Targets = []string{p.Native.Platform}
	}
	validateNative(&p, files)
	return p
}
func zipFiles(files Files) []byte {
	var b bytes.Buffer
	w := zip.NewWriter(&b)
	names := []string{}
	for n := range files {
		names = append(names, n)
	}
	sort.Strings(names)
	for _, name := range names {
		v := files[name]
		require(validPath(name), "invalid file path %s", name)
		h := zip.FileHeader{Name: name, Method: zip.Store, CRC32: crc32.ChecksumIEEE(v), CompressedSize64: uint64(len(v)), UncompressedSize64: uint64(len(v)), ReaderVersion: 20, CreatorVersion: 20}
		writer, e := w.CreateRaw(&h)
		must(e)
		_, e = writer.Write(v)
		must(e)
	}
	must(w.Close())
	return b.Bytes()
}
func unzip(raw []byte, limit int) Files {
	require(len(raw) <= limit, "archive too large")
	z, e := zip.NewReader(bytes.NewReader(raw), int64(len(raw)))
	must(e)
	require(len(z.File) <= maxFiles, "too many entries")
	files := Files{}
	used := map[string]bool{}
	left := int64(limit)
	for _, f := range z.File {
		name := f.Name
		lower := strings.ToLower(name)
		require(validPath(name) && !used[lower] && f.Mode().IsRegular() && f.Method == zip.Store && f.Flags == 0 && f.UncompressedSize64 <= uint64(left), "invalid entry %s", name)
		used[lower] = true
		r, e := f.Open()
		must(e)
		files[name] = bounded(r, left)
		must(r.Close())
		left -= int64(len(files[name]))
	}
	require(bytes.Equal(zipFiles(files), raw), "non-canonical xlpm archive, use xl pm pack")
	return files
}
func collect(dir string, all bool) Files {
	var p Package
	parse(read(filepath.Join(dir, manifest)), &p)
	names := map[string]bool{manifest: true}
	for _, n := range nativeFiles(p) {
		names[n] = true
	}
	for _, n := range []string{"LICENSE", "LICENSE.md", "README.md", "VENDOR.md"} {
		if exists(filepath.Join(dir, n)) {
			names[n] = true
		}
	}
	for _, list := range [][]string{p.Artifact.XL, p.Artifact.C, p.Files} {
		for _, n := range list {
			require(validPath(n), "invalid package file %s", n)
			names[n] = true
		}
	}
	out := Files{}
	total := 0
	must(filepath.WalkDir(dir, func(path string, d fs.DirEntry, e error) error {
		if e != nil {
			return e
		}
		if path == dir {
			return nil
		}
		rel, e := filepath.Rel(dir, path)
		if e != nil {
			return e
		}
		key := filepath.ToSlash(rel)
		if !all && p.native() && !d.IsDir() {
			for _, prefix := range p.Artifact.Includes {
				if strings.HasPrefix(key, prefix+"/") && header(key) {
					names[key] = true
				}
			}
			if !strings.Contains(key, "/") && (header(key) || notice(key)) {
				names[key] = true
			}
		}
		if !all && !names[key] && !d.IsDir() {
			return nil
		}
		if d.IsDir() {
			if !all && (d.Name() == ".git" || d.Name() == ".xlang") {
				return filepath.SkipDir
			}
			return nil
		}
		// SDK source snapshots can include Git checkout metadata. It is not
		// a package input. Keep strict path checks for all archive entries.
		if all && d.Type().IsRegular() && d.Name() == ".gitattributes" {
			return nil
		}
		require(d.Type().IsRegular() && validPath(key), "non-regular or unsupported file %s", key)
		out[key] = read(path)
		total += len(out[key])
		require(total <= maxBytes && len(out) <= maxFiles, "package too large")
		return nil
	}))
	for k := range names {
		if _, ok := out[k]; !ok {
			panic(fmt.Errorf("missing file %s", k))
		}
	}
	return out
}
func unpack(root string, items Files) {
	for n, b := range items {
		require(validPath(n), "unsafe path")
		path := filepath.Join(root, filepath.FromSlash(n))
		must(os.MkdirAll(filepath.Dir(path), 0755))
		must(os.WriteFile(path, b, 0644))
	}
}
func atomic(name string, b []byte) {
	dir := filepath.Dir(name)
	must(os.MkdirAll(dir, 0700))
	f, e := os.CreateTemp(dir, ".xlpm-")
	must(e)
	tmp := f.Name()
	defer os.Remove(tmp)
	_, e = f.Write(b)
	if e == nil {
		e = f.Sync()
	}
	ce := f.Close()
	must(e)
	must(ce)
	must(os.Rename(tmp, name))
}
