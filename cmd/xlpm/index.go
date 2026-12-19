package main

import (
	"crypto/ed25519"
	"encoding/hex"
	"fmt"
	"os"
	"path/filepath"
	"sort"
	"strings"
	"time"
)

type signedPage struct {
	Key, Signer, Certificate, Payload, Signature string
}
type feedPage struct {
	Format                            string
	Base, Next, Head, Issued, Expires int64
	Items                             []Record
}
type registryView struct {
	pages                   []signedPage
	byID                    map[int]Record
	cursor, issued, expires int64
	fetched, legacy         bool
	rows                    []Record
}

func verifyText(key, signature, body string) {
	pk, e := hex.DecodeString(key)
	must(e)
	sig, e := hex.DecodeString(signature)
	must(e)
	require(len(pk) == ed25519.PublicKeySize && ed25519.Verify(pk, []byte(body), sig), "untrusted registry signature")
}
func trustedSigner(signer, cert string) string {
	if signer == "" || signer == publicKey {
		require(cert == "", "unexpected key certificate")
		return publicKey
	}
	verifyText(publicKey, cert, "xlpm-key-1\n"+signer)
	return signer
}
func verifyRelease(signature, digest, signer, cert string) {
	require(len(digest) == 64 && strings.Trim(digest, "0123456789abcdef") == "", "invalid package digest")
	verifyText(trustedSigner(signer, cert), signature, digest)
}

// Cache the signed pages themselves. Reconstruct the state by replaying them,
// including tombstones for withdrawals and quarantines. A mirror is never a trust root.
func (v *registryView) apply(envelope signedPage) int64 {
	require(envelope.Key == publicKey && envelope.Signer != "", "registry identity mismatch")
	verifyText(trustedSigner(envelope.Signer, envelope.Certificate), envelope.Signature, "xlpm-index-1\n"+envelope.Payload)
	var page feedPage
	parse([]byte(envelope.Payload), &page)
	require(page.Format == "xlpm-index-1" && page.Items != nil && len(page.Items) <= 256 &&
		page.Base == v.cursor && page.Next >= page.Base && page.Head >= page.Next &&
		(page.Next > page.Base || page.Head == page.Base) && page.Issued > 0 && page.Issued <= time.Now().Unix()+300 &&
		page.Expires > page.Issued && page.Expires-page.Issued <= 86400, "invalid index cursor or lifetime")
	if v.byID == nil {
		v.byID = map[int]Record{}
	}
	last := page.Base
	for _, m := range page.Items {
		require(m.ID > 0 && m.Seq > last && m.Seq <= page.Next && in([]string{"published", "withdrawn", "blocked"}, m.Status),
			"invalid index record")
		checkRef(Reference{Name: m.Name, Version: m.Version, ABI: m.ABI})
		verifyRelease(m.Signature, m.Digest, m.Signer, m.Certificate)
		if old, ok := v.byID[m.ID]; ok {
			require(m.Digest == old.Digest && m.Name == old.Name && m.Version == old.Version &&
				old.Status != "blocked" && m.Status != "published", "invalid release transition")
		}
		v.byID[m.ID] = m
		last = m.Seq
	}
	v.cursor, v.issued, v.expires = page.Next, page.Issued, page.Expires
	v.pages = append(v.pages, envelope)
	return page.Head
}
func (v *registryView) checkFresh() {
	require(v.expires > time.Now().Unix(), "expired registry index; refresh the index or mirror")
}
func readIndex(path string) registryView {
	var v registryView
	data := optional(path)
	if data == nil {
		return v
	}
	var pages []signedPage
	parse(data, &pages)
	require(len(pages) > 0, "empty signed index")
	var head int64
	for _, p := range pages {
		head = v.apply(p)
	}
	require(head == v.cursor, "incomplete registry index")
	return v
}
func (v *registryView) finish() {
	v.rows = []Record{}
	for _, m := range v.byID {
		if m.Status == "published" {
			v.rows = append(v.rows, m)
		}
	}
	sort.Slice(v.rows, func(i, j int) bool { return v.rows[i].Seq > v.rows[j].Seq })
	v.fetched = true
}
func (c Options) commitIndex(path string, v *registryView) {
	must(os.MkdirAll(filepath.Dir(path), 0700))
	defer acquire(path + ".mutex").Close()
	prior := readIndex(path)
	require(v.cursor >= prior.cursor, "refusing registry rollback")
	revoked := c.blocked()
	for _, m := range v.byID {
		if m.Status == "blocked" {
			revoked[m.Digest] = true
		}
	}
	atomic(filepath.Join(c.Cache, "revocations.json"), pretty(revoked))
	data := pretty(v.pages)
	require(len(data) <= maxBytes, "catalog exceeds cache limit")
	atomic(path, data)
}
func (c Options) index() *registryView {
	v := c.view
	if v == nil {
		v = &registryView{}
	}
	if v.fetched {
		return v
	}
	cache := filepath.Join(c.Cache, "signed-index.json")
	*v = readIndex(cache)
	floor := v.cursor
	if c.Mirror != "" {
		*v = readIndex(filepath.Join(c.Mirror, "signed-index.json"))
		require(len(v.pages) > 0 && v.cursor >= floor, "missing or older mirror index")
	} else if c.Offline {
		require(len(v.pages) > 0, "offline cache miss: signed index")
	} else {
		// Periodically compact long delta chains against a new full snapshot.
		if len(v.pages) >= 32 || v.cursor == 0 {
			*v = registryView{}
		}
		for n := 0; ; n++ {
			require(n < 512, "registry did not converge")
			raw := c.request(fmt.Sprintf("index?since=%d", v.cursor), "", nil)
			if raw == nil {
				require(!exists(cache) && !c.policy.RequireSignedIndex && c.Command != "mirror", "signed registry index required")
				v.fetched, v.legacy = true, true
				return v
			}
			var res struct {
				Code int
				Data signedPage
			}
			parse(raw, &res)
			require(res.Code == 0, "index request failed")
			head := v.apply(res.Data)
			v.checkFresh()
			if head == v.cursor {
				break
			}
		}
		require(v.cursor >= floor, "refusing registry rollback")
	}
	v.checkFresh()
	v.finish()
	if !c.Dry && (!c.Offline || c.Mirror != "") {
		c.commitIndex(cache, v)
	}
	return v
}
func (c Options) mirror() any {
	require(c.Out != "" && !c.Offline && c.Mirror == "", "mirror requires --out <directory> and the official service")
	v := c.index()
	dest := filepath.Join(c.Out, "signed-index.json")
	old := readIndex(dest)
	require(v.cursor >= old.cursor, "refusing mirror rollback")
	downloaded, reused := 0, 0
	var total int64
	for _, m := range v.byID {
		if m.Status == "blocked" {
			continue
		}
		c.policy.checkSource(m.Name, "xlang-official")
		c.allowed(m.Digest)
		file := filepath.Join(c.Out, "objects", m.Digest+".xlpkg")
		if b := optional(file); b != nil && hash(b) == m.Digest {
			reused++
			continue
		}
		downloaded++
		total += int64(m.Bytes)
		if c.Dry {
			continue
		}
		b := c.fetch(m.ID)
		require(hash(b) == m.Digest, "mirror checksum mismatch")
		files := unzip(b, 1<<20)
		p := inspect(files)
		checkRegistryPackage(p, files)
		require(p.Name == m.Name && p.Version == m.Version && p.ABI == m.ABI, "mirror identity mismatch")
		atomic(file, b)
	}
	if !c.Dry {
		must(os.MkdirAll(c.Out, 0700))
		defer acquire(dest + ".mutex").Close()
		require(v.cursor >= readIndex(dest).cursor, "refusing mirror rollback")
		v.checkFresh()
		atomic(dest, pretty(v.pages))
		for _, m := range v.byID {
			if m.Status == "blocked" {
				c.cacheFile(m.Digest)
				file := filepath.Join(c.Out, "objects", m.Digest+".xlpkg")
				if exists(file) {
					must(os.Remove(file))
				}
			}
		}
	}
	return map[string]any{"sequence": v.cursor, "expires": v.expires, "downloaded": downloaded, "bytes": total, "reused": reused}
}
