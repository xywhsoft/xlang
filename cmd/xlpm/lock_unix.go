//go:build linux || darwin || freebsd

package main

import (
	"os"
	"syscall"
)

func acquire(path string) *os.File {
	f, e := os.OpenFile(path, os.O_RDWR|os.O_CREATE, 0600)
	must(e)
	if e = syscall.Flock(int(f.Fd()), syscall.LOCK_EX|syscall.LOCK_NB); e != nil {
		f.Close()
		panic("project packages busy: " + e.Error())
	}
	return f
}
