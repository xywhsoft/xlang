package main

import (
	"fmt"
	"maps"
	"os"
	"path/filepath"
	"sort"
	"strings"
)

// Constraints belong to the project. Package manifests, resolved nodes and
// compiler inputs continue to use exact versions and exact ABIs.
func ranged(v string) bool {
	return len(v) > 0 && strings.ContainsAny(v[:1], "^~<>=")
}
func rangeTerms(v string) []string {
	terms := strings.Fields(v)
	require(len(v) <= 128 && len(terms) > 0 && len(terms) <= 4, "invalid version range %q", v)
	for _, t := range terms {
		op := operator(t)
		value := t[len(op):]
		require(op != "" && verRE.MatchString(value) && !strings.Contains(value, "-"), "invalid version range %q", v)
	}
	return terms
}
func operator(term string) string {
	for _, prefix := range []string{">=", "<=", ">", "<", "=", "^", "~"} {
		if strings.HasPrefix(term, prefix) {
			return prefix
		}
	}
	return ""
}
func accepts(spec, v string, pre bool) bool {
	if spec != "" && !ranged(spec) {
		return spec == v
	}
	if !pre && strings.Contains(v, "-") {
		return false
	}
	if spec == "" {
		return true
	}
	if !verRE.MatchString(v) {
		return false
	}
	for _, t := range rangeTerms(spec) {
		op := operator(t)
		bound := t[len(op):]
		switch op {
		case "=":
			if v != bound {
				return false
			}
		case "<":
			if !newer(bound, v) {
				return false
			}
		case "<=":
			if newer(v, bound) {
				return false
			}
		case ">":
			if !newer(v, bound) {
				return false
			}
		case ">=":
			if newer(bound, v) {
				return false
			}
		case "^", "~":
			if newer(bound, v) {
				return false
			}
			want := strings.Split(bound, ".")
			core, _, _ := strings.Cut(v, "-")
			got := strings.Split(core, ".")
			if got[0] != want[0] {
				return false
			}
			if (op == "~" || want[0] == "0") && got[1] != want[1] {
				return false
			}
			if op == "^" && want[0] == "0" && want[1] == "0" && got[2] != want[2] {
				return false
			}
		}
	}
	return true
}
func checkRequest(r Reference) {
	if ranged(r.Version) {
		rangeTerms(r.Version)
		r.Version = "0.0.0"
	}
	checkRef(r)
}

func (s *solver) candidates(r Reference) []Reference {
	if !ranged(r.Version) {
		return []Reference{r}
	}
	s.policy.checkSource(r.Name, r.Source)
	previous := s.old[r.Name]
	update := s.Command == "update" && strings.SplitN(s.Arg, "@", 2)[0] == r.Name
	pinned := previous.Source == r.Source && previous.ABI == r.ABI && accepts(r.Version, previous.Version, true)
	if s.Locked || pinned && !update && s.Command != "add" {
		require(pinned, "missing compatible lock for %s %s", r.Name, r.Version)
		r.Version = previous.Version
		return []Reference{r}
	}
	var choices []Reference
	seen := map[string]bool{}
	add := func(version, abi string) {
		if !seen[version] && r.ABI == abi && accepts(r.Version, version, s.Pre) {
			c := r
			c.Version = version
			choices = append(choices, c)
			seen[version] = true
		}
	}
	if pinned && !update {
		add(previous.Version, previous.ABI)
	}
	switch r.Source {
	case "sdk":
		opt := s.Options
		opt.Source = "sdk"
		pkg := opt.find(r.Name)
		add(pkg.Version, pkg.ABI)
	case "local":
		dir := s.Source
		if isArchive(dir) {
			p := inspect(unzip(s.readArchive(dir), maxBytes))
			if p.Name == r.Name {
				add(p.Version, p.ABI)
			}
			dir = filepath.Dir(dir)
		}
		if dir != "" && dir != "sdk" {
			files, e := os.ReadDir(dir)
			must(e)
			for _, f := range files {
				if f.IsDir() || !isArchive(f.Name()) || !strings.HasPrefix(f.Name(), r.Name+"-") {
					continue
				}
				v := strings.TrimSuffix(strings.TrimPrefix(f.Name(), r.Name+"-"), filepath.Ext(f.Name()))
				if !accepts(r.Version, v, s.Pre) {
					continue
				}
				p := inspect(unzip(s.readArchive(filepath.Join(dir, f.Name())), maxBytes))
				require(p.Name == r.Name && p.Version == v, "local identity mismatch: %s", f.Name())
				if supports(p.Targets, s.Target) {
					add(v, p.ABI)
				}
			}
		}
	case "xlang-official":
		opt := s.Options
		opt.Source = "xlang-official"
		for _, m := range opt.catalog() {
			if m.Name == r.Name && in(strings.Split(m.Targets, ","), s.Target) {
				add(m.Version, m.ABI)
			}
		}
	}
	require(len(choices) > 0, "no compatible release of %s %s#abi%s for %s", r.Name, r.Version, r.ABI, s.Target)
	sort.Slice(choices, func(i, j int) bool {
		if pinned && !update && (choices[i].Version == previous.Version || choices[j].Version == previous.Version) {
			return choices[i].Version == previous.Version && choices[j].Version != previous.Version
		}
		return newer(choices[i].Version, choices[j].Version)
	})
	return choices
}

// Retry only version conflicts. Never silently downgrade on verification,
// source-policy, IO, checksum or signature failures.
type resolutionConflict string

func (s *solver) attempt(refs []Reference) (conflict resolutionConflict) {
	defer func() {
		if problem := recover(); problem != nil {
			var ok bool
			conflict, ok = problem.(resolutionConflict)
			if !ok {
				panic(problem)
			}
		}
	}()
	for _, r := range refs {
		s.visit(r, "project")
	}
	return ""
}
func (s *solver) resolve(refs []Reference) {
	groups := [][]Reference{}
	for _, r := range refs {
		if supports(r.Targets, s.Target) {
			groups = append(groups, s.candidates(r))
		}
	}
	picks := make([]int, len(groups))
	for trial := 0; trial < 256; trial++ {
		next := *s
		next.graph = Graph{}
		next.active = map[string]bool{}
		next.singleton = map[string]string{}
		next.chains = map[string]string{}
		next.contents = maps.Clone(s.contents)
		next.sets = maps.Clone(s.sets)
		direct := make([]Reference, len(groups))
		for i, g := range groups {
			direct[i] = g[picks[i]]
		}
		err := next.attempt(direct)
		if err == "" {
			maps.Copy(s.contents, next.contents)
			maps.Copy(s.sets, next.sets)
			s.graph = next.graph
			s.changes = next.changes
			return
		}
		i := len(groups) - 1
		for ; i >= 0; i-- {
			picks[i]++
			if picks[i] < len(groups[i]) {
				break
			}
			picks[i] = 0
		}
		if i < 0 {
			panic(fmt.Errorf("%s on %s", err, s.Target))
		}
	}
	panic("version search exceeded 256 combinations; narrow the direct constraints")
}
