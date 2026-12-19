package main

import (
	"encoding/json"
	"fmt"
	"os"
	"path/filepath"
	"runtime"
	"sort"
	"strconv"
	"strings"
)

type Options struct {
	Mirror, Revision                                                   string
	view                                                               *registryView
	policy                                                             sourcePolicy
	Snapshot, Expect                                                   string
	Preview                                                            bool
	Command, Project, Target, Source, Out, From, Arg, Cache, SDK       string
	JSON, Dry, Offline, Locked, Draft, Submit, Pre, TokenStdin, Native bool
}

func options(args []string) Options {
	exe, e := os.Executable()
	must(e)
	cache, e := os.UserCacheDir()
	must(e)
	c := Options{Cache: filepath.Join(cache, "xlang", "xlpm"), SDK: filepath.Dir(exe), Target: "linux_x64"}
	if runtime.GOOS == "windows" {
		c.Target = "win_x64"
	}
	if v := os.Getenv("XLPM_CACHE"); v != "" {
		c.Cache = v
	}
	values := map[string]*string{"--revision": &c.Revision, "--project": &c.Project, "--target": &c.Target, "--source": &c.Source, "--out": &c.Out, "--from": &c.From, "--snapshot": &c.Snapshot, "--expect": &c.Expect}
	flags := map[string]*bool{"--json": &c.JSON, "--dry-run": &c.Dry, "--locked": &c.Locked, "--offline": &c.Offline, "--submit": &c.Submit, "--draft": &c.Draft, "--pre": &c.Pre, "--token-stdin": &c.TokenStdin, "--allow-native": &c.Native}
	flags["--preview"] = &c.Preview
	for i := 0; i < len(args); i++ {
		s := args[i]
		if i == 0 {
			c.Command = s
			continue
		}
		if v, ok := values[s]; ok {
			i++
			require(i < len(args) && args[i] != "", "expected value for %s", s)
			*v = args[i]
		} else if v, ok := flags[s]; ok {
			*v = true
		} else {
			require(!strings.HasPrefix(s, "-") && c.Arg == "", "unexpected argument %s", s)
			c.Arg = s
		}
	}
	validateTargets([]string{c.Target})
	if c.Preview {
		c.Dry = true
	}
	require(c.Snapshot == "" || c.Command == "verify", "--snapshot is reserved for compiler verification")
	return c
}
func main() {
	defer func() {
		if e := recover(); e != nil {
			if in(os.Args, "--json") {
				json.NewEncoder(os.Stdout).Encode(map[string]any{"ok": false, "error": fmt.Sprint(e)})
			} else {
				fmt.Fprintln(os.Stderr, "xl pm:", e)
			}
			os.Exit(1)
		}
	}()
	c := options(os.Args[1:])
	v := c.run()
	if c.Command == "verify" {
		return
	}
	if c.JSON {
		must(json.NewEncoder(os.Stdout).Encode(map[string]any{"ok": true, "data": v}))
		return
	}
	switch result := v.(type) {
	case string:
		fmt.Println(result)
	case []Record:
		for _, item := range result {
			fmt.Printf("%-30s %-14s %-20s %s\n", item.Name, item.Version, item.Targets, item.Description)
		}
		if len(result) == 0 {
			fmt.Println("No matching packages.")
		}
	default:
		fmt.Print(string(pretty(result)))
	}
}
func (c Options) run() any {
	c.view = &registryView{}
	c.loadPolicy()
	require(c.Revision == "" || c.Command == "publish", "--revision is for publish only")
	if c.Command == "mirror" {
		return c.mirror()
	}
	switch c.Command {
	case "init":
		name := c.Arg
		checkID(name)
		require(strings.Contains(name, ".") && strings.ToLower(name) == name, "use a lowercase publisher.name")
		require(!exists(name), "destination already exists")
		must(os.Mkdir(name, 0755))
		pkg := map[string]any{"format": "xlang-package-1", "name": name, "version": "0.1.0", "abiVersion": "1",
			"description": name, "license": "", "targets": targets, "artifact": map[string]any{"kind": "source", "xlSources": []string{"src/api.xl"}}}
		unpack(name, Files{manifest: pretty(pkg), "src/api.xl": []byte("export func answer() as int\n    return 42\nend\n"), "README.md": []byte("# " + name + "\n")})
		return "Created " + name + "; add your license and description before publishing."
	case "pack":
		dir := c.Arg
		if dir == "" {
			dir = "."
		}
		files := collect(dir, false)
		pkg := inspect(files)
		require(!pkg.native() || len(pkg.Targets) > 0, "native archive needs explicit targets or native.platform")
		raw := zipFiles(files)
		unzip(raw, maxBytes)
		require(c.Expect == "" || c.Expect == hash(raw), "package changed after preview")
		if c.Out == "" {
			c.Out = pkg.Name + "-" + pkg.Version + ".xlpkg"
		}
		require(strings.HasSuffix(c.Out, ".xlpkg"), "output must end in .xlpkg")
		if !c.Dry {
			atomic(c.Out, raw)
		}
		return map[string]any{"archive": c.Out, "bytes": len(raw), "sha256": hash(raw), "files": sorted(files), "native": pkg.native(), "targets": pkg.Targets}
	case "pack-set":
		return c.packSet()
	case "inspect":
		return c.inspectArchive()
	case "review":
		return c.review()
	case "search", "info", "download", "publish", "login", "logout", "audit", "sync":
		return c.registry()
	case "add", "remove", "restore", "update", "list", "outdated", "explain", "export", "verify":
		return c.project()
	default:
		panic(fmt.Errorf("unknown command %q; run xl pm --help", c.Command))
	}
}
func sorted[T any](m map[string]T) []string {
	a := make([]string, 0, len(m))
	for k := range m {
		a = append(a, k)
	}
	sort.Strings(a)
	return a
}
func parts(spec string) (string, string) {
	name, v, explicit := strings.Cut(spec, "@")
	checkID(name)
	if explicit {
		if ranged(v) {
			rangeTerms(v)
		} else {
			require(verRE.MatchString(v) || legacyRE.MatchString(v), "expected name@version")
		}
	}
	return name, v
}
func newer(a, b string) bool {
	ac, ap, _ := strings.Cut(a, "-")
	bc, bp, _ := strings.Cut(b, "-")
	av, bv := strings.Split(ac, "."), strings.Split(bc, ".")
	if len(av) != 3 || len(bv) != 3 {
		return a > b
	}
	for i := range av {
		x, _ := strconv.Atoi(av[i])
		y, _ := strconv.Atoi(bv[i])
		if x != y {
			return x > y
		}
	}
	if ap == "" || bp == "" {
		return ap == "" && bp != ""
	}
	x, y := strings.Split(ap, "."), strings.Split(bp, ".")
	for i := 0; i < len(x) && i < len(y); i++ {
		if x[i] != y[i] {
			u, e := strconv.Atoi(x[i])
			v, f := strconv.Atoi(y[i])
			if e == nil && f == nil {
				return u > v
			}
			if e == nil || f == nil {
				return e != nil
			}
			return x[i] > y[i]
		}
	}
	return len(x) > len(y)
}
