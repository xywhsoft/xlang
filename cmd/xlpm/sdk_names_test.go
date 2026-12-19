package main

import (
	"os"
	"path/filepath"
	"testing"
)

func TestBundledBindingNames(t *testing.T) {
	for _, name := range []string{"xhttp-client", "xws-group", "xhttp.body", "org.http-client", "_expat"} {
		checkID(name)
	}
	for _, name := range []string{"xws-", "-xws", "a--b", "a..b", "a.-b", "a/b", "xws client"} {
		if idRE.MatchString(name) {
			t.Errorf("invalid identifier accepted: %q", name)
		}
	}
}

func TestBundledVendorMetadata(t *testing.T) {
	dir := t.TempDir()
	if err := os.Mkdir(filepath.Join(dir, "vendor"), 0755); err != nil {
		t.Fatal(err)
	}
	for file, data := range map[string]string{
		manifest:                `{"name":"xws-client"}`,
		"vendor/.gitattributes": "*.h text eol=lf",
		"vendor/LICENSE":        "license",
		"vendor/xws.h":          "/* API */",
	} {
		if err := os.WriteFile(filepath.Join(dir, file), []byte(data), 0644); err != nil {
			t.Fatal(err)
		}
	}
	files := collect(dir, true)
	if len(files) != 3 || files["vendor/.gitattributes"] != nil || files["vendor/LICENSE"] == nil || files["vendor/xws.h"] == nil {
		t.Fatal("unexpected SDK package files")
	}
	if validPath("vendor/.gitattributes") {
		t.Fatal("hidden files must still be rejected in archives")
	}
}
