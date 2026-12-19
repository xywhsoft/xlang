package main

import (
	"bytes"
	"crypto/ed25519"
	"encoding/hex"
	"encoding/json"
	"fmt"
	"net/http"
	"os"
	"path/filepath"
	"strings"
	"time"
)

// Only tests override the origin or key. Neither the working tree nor a project
// may redirect an authenticated request or supply the official trust root.
var origin = "https://xge.xywhsoft.com/api/v1/xlpm/"
var publicKey = "0e18e7ee624408455fddc85944fec094cbc9392912b2d89fa26e56a24842d91b"
var transport = &http.Client{Timeout: 45 * time.Second, CheckRedirect: func(*http.Request, []*http.Request) error { return http.ErrUseLastResponse }}

type Record struct {
	ID          int    `json:"id"`
	Name        string `json:"name"`
	Version     string `json:"version"`
	ABI         string `json:"abiVersion"`
	Targets     string `json:"targets"`
	License     string `json:"license"`
	Description string `json:"description"`
	Digest      string `json:"sha256"`
	Signature   string `json:"signature"`
	Status      string `json:"status"`
	Bytes       int    `json:"bytes"`
	Downloads   int    `json:"downloads"`
}
type Response struct {
	Code    int
	Message string
	Data    struct {
		Key   string
		Items []Record
		Actor int
	}
}

func verifySignature(signature, digest string) {
	key, e := hex.DecodeString(publicKey)
	must(e)
	sig, e := hex.DecodeString(signature)
	must(e)
	require(len(key) == ed25519.PublicKeySize && len(digest) == 64 && ed25519.Verify(key, []byte(digest), sig), "untrusted package signature")
}
func (c Options) request(path, token string, body []byte) []byte {
	require(!c.Offline, "offline: remote request disabled")
	method := "GET"
	if body != nil {
		method = "POST"
	}
	req, e := http.NewRequest(method, origin+path, bytes.NewReader(body))
	must(e)
	if token != "" {
		req.Header.Set("Authorization", "Bearer "+token)
	}
	if body != nil {
		req.Header.Set("Content-Type", "application/octet-stream")
	}
	res, e := transport.Do(req)
	must(e)
	defer res.Body.Close()
	data := bounded(res.Body, maxBytes)
	if res.StatusCode != 200 {
		var err Response
		_ = json.Unmarshal(data, &err)
		panic(fmt.Errorf("xlpm registry HTTP %d %s", res.StatusCode, err.Message))
	}
	return data
}
func (c Options) query(path, token string, body []byte) Response {
	raw := c.request(path, token, body)
	var res Response
	parse(raw, &res)
	require(res.Code == 0, "%s", res.Message)
	if body == nil {
		require(res.Data.Key == publicKey && res.Data.Items != nil, "registry identity mismatch or invalid catalog")
	}
	return res
}
func (c Options) fetch(id int) []byte {
	require(id > 0, "invalid archive ID")
	return c.request(fmt.Sprintf("archive?id=%d", id), "", nil)
}
func (c Options) catalog() []Record {
	if c.Source == "sdk" {
		var out []Record
		seen := map[string]bool{}
		for _, dir := range []string{"toolchains/targets/" + c.Target + "/extlibs", "toolchains/packages/common", "extlibs"} {
			list, _ := os.ReadDir(filepath.Join(c.SDK, dir))
			for _, item := range list {
				name := item.Name()
				if !item.IsDir() || !idRE.MatchString(name) || seen[name] {
					continue
				}
				base := c.sdkRoot(name)
				if base == "" {
					continue
				}
				seen[name] = true
				var p Package
				parse(read(filepath.Join(base, manifest)), &p)
				out = append(out, Record{Name: p.Name, Version: p.Version, ABI: p.ABI, Targets: c.Target, Description: "SDK", Status: "bundled"})
			}
		}
		return out
	}
	require(c.Source == "" || c.Source == "xlang-official", "unknown registry")
	path := filepath.Join(c.Cache, "catalog.json")
	if c.Offline {
		var out []Record
		parse(read(path), &out)
		return out
	}
	rows := c.query("catalog", "", nil).Data.Items
	if !c.Dry {
		atomic(path, pretty(rows))
	}
	return rows
}
func (c Options) choose(name, v string) Record {
	var best Record
	for _, m := range c.catalog() {
		if m.Name != name || !in(strings.Split(m.Targets, ","), c.Target) || v != "" && m.Version != v || v == "" && !c.Pre && strings.Contains(m.Version, "-") {
			continue
		}
		if best.Version == "" || newer(m.Version, best.Version) {
			best = m
		}
	}
	require(best.Name != "", "%s %s not available for %s", name, v, c.Target)
	checkRef(Reference{Name: name, ABI: best.ABI, Version: best.Version})
	if c.Source != "sdk" {
		verifySignature(best.Signature, best.Digest)
	}
	return best
}
func (c Options) sync() {
	rows := c.query("revocations", "", nil).Data.Items
	blocked := c.blocked()
	for _, m := range rows {
		c.cacheFile(m.Digest)
		blocked[m.Digest] = true
	}
	atomic(filepath.Join(c.Cache, "revocations.json"), pretty(blocked))
}
func (c Options) blocked() map[string]bool {
	list := map[string]bool{}
	if raw := optional(filepath.Join(c.Cache, "revocations.json")); raw != nil {
		parse(raw, &list)
		require(list != nil, "invalid revocation list")
	}
	return list
}
func (c Options) allowed(digest string) {
	require(!c.blocked()[digest], "quarantined package %s", digest)
}
func tokenPath() string {
	dir, e := os.UserConfigDir()
	must(e)
	return filepath.Join(dir, "xlang", "xlpm", "xge.token")
}
func (c Options) registry() any {
	switch c.Command {
	case "login":
		require(c.TokenStdin, "pass a short-lived XGE member access token with --token-stdin")
		token := strings.TrimSpace(string(bounded(os.Stdin, 4096)))
		require(token != "", "empty token")
		res := c.query("creator", token, nil)
		require(res.Data.Actor > 0, "not a member")
		if !c.Dry {
			atomic(tokenPath(), []byte(token))
		}
		return fmt.Sprintf("Signed in as member #%d", res.Data.Actor)
	case "logout":
		if !c.Dry && exists(tokenPath()) {
			must(os.Remove(tokenPath()))
		}
		return "Removed local login."
	case "publish":
		require(!(c.Submit && c.Draft), "choose either --draft or --submit")
		b := read(c.Arg)
		pkg := inspect(unzip(b, 1<<20))
		require(c.Expect == "" || hash(b) == c.Expect, "archive changed after preview")
		if c.Preview {
			require(!pkg.native() && verRE.MatchString(pkg.Version) && pkg.License != "" && pkg.Description != "" && len(pkg.Targets) > 0, "expected a pure xlang package with license, description and targets")
			return map[string]any{"fingerprint": hash(b), "name": pkg.Name, "version": pkg.Version, "license": pkg.License, "description": pkg.Description, "bytes": len(b)}
		}
		require(!pkg.native() && verRE.MatchString(pkg.Version) && pkg.License != "" && pkg.Description != "" && len(pkg.Targets) > 0, "online submissions require pure xlang, SemVer, license, description and targets")
		if c.Dry {
			return pkg
		}
		mode := "draft"
		if c.Submit {
			mode = "submit"
		}
		token := os.Getenv("XLPM_TOKEN")
		if token == "" {
			token = string(optional(tokenPath()))
		}
		require(token != "", "run xl pm login --token-stdin first")
		return c.query("uploads?mode="+mode, token, b).Message
	case "search":
		out := []Record{}
		for _, m := range c.catalog() {
			if in(strings.Split(m.Targets, ","), c.Target) && strings.Contains(strings.ToLower(m.Name+" "+m.Description+" "+m.License), strings.ToLower(c.Arg)) {
				out = append(out, m)
			}
		}
		return out
	case "sync", "audit":
		if !c.Offline && !c.Dry {
			c.sync()
		}
		if c.Command == "audit" {
			c.Command = "verify"
			c.project()
			return "Verified installed files and checked known revocations."
		}
		return sorted(c.blocked())
	case "info", "download":
		n, v := parts(c.Arg)
		m := c.choose(n, v)
		if c.Command == "info" || c.Dry {
			return m
		}
		require(c.Source != "sdk", "SDK packages are already installed")
		c.sync()
		c.allowed(m.Digest)
		b := c.fetch(m.ID)
		require(hash(b) == m.Digest, "download checksum mismatch")
		p := inspect(unzip(b, maxBytes))
		require(p.Name == n && p.Version == m.Version && p.ABI == m.ABI && !p.native(), "archive identity mismatch")
		if c.Out == "" {
			c.Out = m.Name + "-" + m.Version + ".xlpkg"
		}
		require(strings.HasSuffix(c.Out, ".xlpkg"), "expected .xlpkg output")
		atomic(c.Out, b)
		return c.Out
	}
	panic("unknown registry command")
}
