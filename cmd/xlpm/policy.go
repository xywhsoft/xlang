package main

import (
	"bytes"
	"encoding/json"
	"io"
	"os"
	"path/filepath"
	"strings"
)

// Only user-controlled configuration may restrict package origins. A project
// cannot register a server, trust key or arbitrary download endpoint.
type sourcePolicy struct {
	Sources            []string          `json:"sources"`
	Namespaces         map[string]string `json:"namespaces"`
	DenyNative         bool              `json:"denyNative"`
	RequireSignedIndex bool              `json:"requireSignedIndex"`
}

var knownSources = []string{"local", "sdk", "xlang-official"}

func (c *Options) loadPolicy() {
	if c.Mirror == "" {
		c.Mirror = os.Getenv("XLPM_MIRROR")
	}
	require(c.Mirror == "" || filepath.IsAbs(c.Mirror), "XLPM_MIRROR must be an absolute path")
	config := os.Getenv("XLPM_POLICY")
	if config == "" {
		dir, e := os.UserConfigDir()
		if e != nil {
			return
		}
		config = filepath.Join(dir, "xlang", "xlpm", "policy.json")
		if !exists(config) {
			return
		}
	}
	require(filepath.IsAbs(config), "XLPM_POLICY must be an absolute path")
	d := json.NewDecoder(bytes.NewReader(read(config)))
	d.DisallowUnknownFields()
	var policy *sourcePolicy
	must(d.Decode(&policy))
	require(policy != nil, "invalid policy")
	c.policy = *policy
	require(d.Decode(new(any)) == io.EOF, "invalid policy")
	for _, src := range c.policy.Sources {
		require(in(knownSources, src), "unknown source %s", src)
	}
	for name, src := range c.policy.Namespaces {
		checkID(name)
		require(in(knownSources, src), "unknown source %s", src)
	}
}
func (p sourcePolicy) checkSource(name, src string) {
	if src == "" {
		src = "xlang-official"
	}
	require(p.Sources == nil || in(p.Sources, src), "source policy denies %s for %s", src, name)
	for part := name; ; {
		if expected, ok := p.Namespaces[part]; ok {
			require(src == expected, "source policy requires %s for %s, found %s", expected, name, src)
			return
		}
		i := strings.LastIndexByte(part, '.')
		if i < 0 {
			return
		}
		part = part[:i]
	}
}
