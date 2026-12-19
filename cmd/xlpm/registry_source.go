package main

import (
	"bytes"
	"encoding/json"
	"strings"
	"unicode/utf8"
)

// Only the source subset inspected by xadmin can arrive through the public
// feed. Dynamic libraries, build hooks and SDK link flags remain local.
func checkRegistryPackage(p Package, files Files) {
	var root, artifact map[string]json.RawMessage
	parse(files[manifest], &root)
	parse(root["artifact"], &artifact)
	for k := range root {
		require(in([]string{"format", "name", "version", "abiVersion", "artifact", "targets", "description", "license", "dependencies", "kind"}, k), "unsupported public field %s", k)
	}
	for k := range artifact {
		require(in([]string{"kind", "xlSources", "cSources"}, k), "unsupported public artifact field %s", k)
	}
	require(len(files) <= 128 && len(p.Artifact.C) <= 32, "too many source files")
	if len(p.Artifact.C) > 0 {
		require(len(p.Dependencies) == 0 && (len(bytes.TrimSpace(files["LICENSE"])) > 0 || len(bytes.TrimSpace(files["LICENSE.md"])) > 0), "public C source requires a license file and no external dependencies")
		for _, n := range p.Artifact.C {
			require(strings.HasSuffix(n, ".c"), "invalid C source %s", n)
		}
	}
	for n, body := range files {
		require(in([]string{manifest, "README.md", "LICENSE", "LICENSE.md"}, n) || strings.HasSuffix(n, ".xl") || in(p.Artifact.C, n), "unsupported public file %s", n)
		require(utf8.Valid(body) && !bytes.Contains(body, []byte{0}), "expected UTF-8 source %s", n)
	}
}
