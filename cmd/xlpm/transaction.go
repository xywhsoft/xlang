package main

import (
	"bytes"
	"os"
	"path/filepath"
)

// The manifest is written last. A stage becomes visible in one rename, so
// a killed writer leaves either no busy marker or a complete recovery plan.
// Only platform names, never arbitrary filesystem paths, come from the plan.
type transaction struct {
	Format, Before, After, Next string
	Old                         []byte
	Targets                     []string
}

func replaceLock(file string, data []byte) {
	if data == nil {
		must(os.Remove(file + ".lock.json"))
	} else {
		atomic(file+".lock.json", data)
	}
}

// Caller owns the project's OS lock. Repeating a partially completed rollback
// is safe. Never overwrite a concurrent manifest edit or a third lock version.
func settle(store, file string) {
	busy := store + ".busy"
	safeRoot(busy)
	var j transaction
	parse(read(filepath.Join(busy, "transaction.json")), &j)
	require(j.Format == "xlpm-install-1" && len(j.Targets) > 0 && len(j.Targets) <= 3, "invalid install journal")
	validateTargets(j.Targets)
	current := optional(file + ".lock.json")
	saved := hash(current) == j.Next && hash(read(file)) == j.After
	for _, t := range j.Targets {
		if exists(filepath.Join(busy, t)) {
			saved = false
		}
	}
	if !saved {
		for _, t := range j.Targets {
			live, pending, prior := filepath.Join(store, t), filepath.Join(busy, t), filepath.Join(busy, t+".before")
			if !exists(pending) {
				checkManaged(live)
				must(os.Rename(live, pending))
			}
			if exists(prior) {
				checkManaged(prior)
				must(os.Rename(prior, live))
			}
		}
		if !bytes.Equal(current, j.Old) && hash(current) == j.Next {
			require(hash(read(file)) == j.Before, "project changed during interrupted install; check project and lock before restoring")
			if j.Old != nil {
				var l Lock
				parse(j.Old, &l)
				require(l.Format == lockVersion, "invalid previous lock")
			}
			replaceLock(file, j.Old)
		}
	}
	// Detach before deleting backups. A second interruption during cleanup
	// cannot make the next writer replay an incomplete journal.
	discard, e := os.MkdirTemp(filepath.Dir(store), ".retired-")
	must(e)
	defer os.RemoveAll(discard)
	must(os.Rename(busy, filepath.Join(discard, "done")))
}
