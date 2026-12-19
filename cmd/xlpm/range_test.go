package main

import (
	"bytes"
	"path/filepath"
	"testing"
)

func TestRangeBounds(t *testing.T) {
	for _, tc := range []struct {
		constraint, version string
		ok                  bool
	}{
		{"^1.2.3", "1.9.0", true}, {"^1.2.3", "2.0.0", false}, {"^0.1.2", "0.2.0", false},
		{"^0.0.2", "0.0.3", false}, {"~1.2.0", "1.2.10", true}, {"~1.2.0", "1.3.0", false},
		{">=1.2.0 <2.0.0", "1.2.0", true}, {">=1.2.0 <2.0.0", "2.0.0", false},
		{"^1.0.0", "1.1.0-beta", false}, {"1.1.0-beta", "1.1.0-beta", true},
	} {
		if accepts(tc.constraint, tc.version, false) != tc.ok {
			t.Errorf("range %s and version %s", tc.constraint, tc.version)
		}
	}
	rejects(t, "invalid version range", func() { rangeTerms("^1.2.3 not-a-bound") })
}
func TestRangeResolution(t *testing.T) {
	c := projectFixture(t)
	add := func(name, v string, deps ...Reference) {
		atomic(filepath.Join(c.Source, name+"-"+v+".xlpkg"), fixture(name, v, deps...))
	}
	one := Reference{Name: "demo.shared", Version: "1.0.0", ABI: "1"}
	two := one
	two.Version = "2.0.0"
	add(one.Name, one.Version)
	add(two.Name, two.Version)
	add("demo.left", "1.0.0", one)
	add("demo.left", "1.3.0", two)
	add("demo.right", "1.0.0", one)
	c.Command = "add"
	c.Arg = "demo.left@^1.0.0"
	first := c.run().(Lock)
	if first.Targets[c.Target]["demo.left"].Version != "1.3.0" {
		t.Fatal("latest compatible selection failed")
	}
	c.Arg = "demo.right"
	resolved := c.run().(Lock)
	if resolved.Targets[c.Target]["demo.left"].Version != "1.0.0" || !bytes.Contains(read(c.Project), []byte("^1.0.0")) {
		t.Fatal("expected exact transitive conflict to select lower compatible release")
	}
	add("demo.left", "1.4.0", one)
	add("demo.left", "2.0.0", one)
	c.Arg = ""
	c.Command = "restore"
	c.Locked = true
	c.Offline = true
	pinned := c.run().(Lock)
	if !bytes.Equal(pretty(resolved), pretty(pinned)) {
		t.Fatal("restore drift")
	}
	c.Command = "update"
	c.Arg = "demo.left"
	c.Locked = false
	upgraded := c.run().(Lock)
	if upgraded.Targets[c.Target]["demo.left"].Version != "1.4.0" || !bytes.Contains(read(c.Project), []byte("^1.0.0")) {
		t.Fatal("update escaped the range")
	}
	raw := read(c.Project)
	lock := read(c.Project + ".lock.json")
	c.Arg = "demo.left@~1.3.0"
	rejects(t, "conflicting dependencies", func() { c.run() })
	if !bytes.Equal(raw, read(c.Project)) || !bytes.Equal(lock, read(c.Project+".lock.json")) {
		t.Fatal("conflict changed project")
	}
}
