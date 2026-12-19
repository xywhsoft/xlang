package main

import (
	"os"
	"syscall"
)

// Share mode zero keeps other writers out. Windows releases the handle even
// if the IDE or package process is terminated before it can run defers.
func acquire(path string) *os.File {
	p, e := syscall.UTF16PtrFromString(path)
	must(e)
	h, e := syscall.CreateFile(p, syscall.GENERIC_WRITE, 0, nil,
		syscall.OPEN_ALWAYS, syscall.FILE_ATTRIBUTE_NORMAL, 0)
	require(e == nil, "project packages busy or inaccessible: %v", e)
	return os.NewFile(uintptr(h), path)
}
