package main

import (
	"bytes"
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
	Seq         int64  `json:"seq,omitempty"`
	Signer      string `json:"signer,omitempty"`
	Certificate string `json:"certificate,omitempty"`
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
	Native      int    `json:"native,omitempty"`
	Validation  string `json:"validation,omitempty"`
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
	verifyRelease(signature, digest, "", "")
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
	if res.StatusCode == 404 && strings.HasPrefix(path, "index?") {
		return nil
	}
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
	if c.Mirror != "" {
		row, ok := c.index().byID[id]
		require(ok && row.Status != "blocked", "mirror package unavailable")
		c.cacheFile(row.Digest)
		return read(filepath.Join(c.Mirror, "objects", row.Digest+".xlpkg"))
	}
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
	v := c.index()
	if v.legacy && v.rows == nil {
		v.rows = c.query("catalog", "", nil).Data.Items
	}
	return v.rows
}
func (c Options) choose(name, v string) Record {
	var best Record
	for _, m := range c.catalog() {
		if m.Name != name || !in(strings.Split(m.Targets, ","), c.Target) || !accepts(v, m.Version, c.Pre) {
			continue
		}
		if best.Version == "" || newer(m.Version, best.Version) {
			best = m
		}
	}
	require(best.Name != "", "%s %s not available for %s", name, v, c.Target)
	checkRef(Reference{Name: name, ABI: best.ABI, Version: best.Version})
	if c.Source != "sdk" {
		verifyRelease(best.Signature, best.Digest, best.Signer, best.Certificate)
	}
	return best
}
func (c Options) sync() {
	if !c.index().legacy {
		return
	}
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
	if c.Dry && c.view != nil {
		for _, m := range c.view.byID {
			require(m.Digest != digest || m.Status != "blocked", "quarantined package %s", digest)
		}
	}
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
		files := unzip(b, 1<<20)
		pkg := inspect(files)
		require(verRE.MatchString(pkg.Version) && pkg.License != "" && pkg.Description != "" && len(pkg.Targets) > 0, "submissions need SemVer, license, description and targets")
		checkRegistryPackage(pkg, files)
		require(c.Expect == "" || hash(b) == c.Expect, "archive changed after preview")
		if c.Preview {
			return map[string]any{"fingerprint": hash(b), "name": pkg.Name, "version": pkg.Version, "license": pkg.License, "description": pkg.Description, "bytes": len(b), "native": pkg.native()}
		}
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
		if c.Revision != "" {
			require(len(c.Revision) <= 10 && strings.Trim(c.Revision, "0123456789") == "" && c.Revision[0] != '0', "invalid revision")
			mode += "&revision=" + c.Revision
		}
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
		if (!c.Offline || c.Mirror != "") && !c.Dry {
			c.sync()
		}
		if c.Command == "audit" {
			c.Command = "verify"
			c.project()
			return "Verified installed files and checked known revocations."
		}
		if c.view != nil && c.view.fetched && !c.view.legacy {
			return map[string]any{"sequence": c.view.cursor, "expires": c.view.expires, "revoked": sorted(c.blocked())}
		}
		return sorted(c.blocked())
	case "info", "download":
		n, v := parts(c.Arg)
		if c.Command == "download" {
			c.policy.checkSource(n, c.Source)
		}
		m := c.choose(n, v)
		if c.Command == "info" || c.Dry {
			return m
		}
		require(c.Source != "sdk", "SDK packages are already installed")
		c.sync()
		c.allowed(m.Digest)
		b := c.fetch(m.ID)
		require(hash(b) == m.Digest, "download checksum mismatch")
		files := unzip(b, 1<<20)
		p := inspect(files)
		checkRegistryPackage(p, files)
		require(p.Name == n && p.Version == m.Version && p.ABI == m.ABI && supports(p.Targets, c.Target), "archive identity mismatch")
		if c.Out == "" {
			c.Out = m.Name + "-" + m.Version + ".xlpkg"
		}
		require(strings.HasSuffix(c.Out, ".xlpkg"), "expected .xlpkg output")
		atomic(c.Out, b)
		return c.Out
	}
	panic("unknown registry command")
}
