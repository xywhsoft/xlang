// Package main provides a small, length-delimited C ABI for WebAuthn relying parties.
package main

/*
#include <stddef.h>
#include <stdlib.h>
*/
import "C"

import (
	"bytes"
	"encoding/base64"
	"encoding/hex"
	"encoding/json"
	"net"
	"net/url"
	"runtime/cgo"
	"strconv"
	"strings"
	"sync/atomic"
	"time"
	"unicode/utf8"
	"unsafe"

	"github.com/go-webauthn/webauthn/protocol"
	"github.com/go-webauthn/webauthn/protocol/webauthncose"
	wa "github.com/go-webauthn/webauthn/webauthn"
)

type account struct {
	id            []byte
	name, display string
	credentials   []wa.Credential
}

func (a *account) WebAuthnID() []byte                   { return a.id }
func (a *account) WebAuthnName() string                 { return a.name }
func (a *account) WebAuthnDisplayName() string          { return a.display }
func (a *account) WebAuthnCredentials() []wa.Credential { return a.credentials }

// The application loads this record from its trusted store, never from the browser.
type saved struct {
	Version    int
	RP         string
	User       []byte
	Credential wa.Credential
}

type config struct {
	RP, Origin, Site, UserHex, Name, Display, Record string
	Login                                            bool
}

type ticket struct {
	rp                  *wa.WebAuthn
	user                *account
	session             *wa.SessionData
	login               bool
	used                atomic.Bool
	options, record, id *C.char
	count               uint32
}

func validOrigin(rp, origin string) bool {
	if rp == "" || len(rp) > 253 || strings.ToLower(rp) != rp || net.ParseIP(rp) != nil {
		return false
	}
	u, err := url.Parse(origin)
	if err != nil || u.Hostname() != rp || origin != u.Scheme+"://"+u.Host || u.User != nil {
		return false
	}
	if u.Scheme != "https" && !(rp == "localhost" && u.Scheme == "http") {
		return false
	}
	if u.Port() == "" {
		return u.Host == rp
	}
	port, err := strconv.Atoi(u.Port())
	return err == nil && port > 0 && port <= 65535 && u.Host == net.JoinHostPort(rp, strconv.Itoa(port))
}

func begin(b []byte) *ticket {
	var input config
	if !utf8.Valid(b) || json.Unmarshal(b, &input) != nil || !validOrigin(input.RP, input.Origin) ||
		input.Site == "" || len(input.Site) > 128 {
		return nil
	}
	id, err := hex.DecodeString(input.UserHex)
	if err != nil || len(id) == 0 || len(id) > 64 {
		return nil
	}
	user := &account{id: id, name: input.Name, display: input.Display}
	if input.Login {
		var record saved
		if json.Unmarshal([]byte(input.Record), &record) != nil || record.Version != 1 ||
			record.RP != input.RP || !bytes.Equal(record.User, id) ||
			len(record.Credential.ID) == 0 || len(record.Credential.PublicKey) == 0 ||
			record.Credential.Authenticator.CloneWarning {
			return nil
		}
		user.credentials = []wa.Credential{record.Credential}
	} else if input.Name == "" || input.Display == "" || len(input.Name) > 256 || len(input.Display) > 256 {
		return nil
	}
	timeout := wa.TimeoutConfig{Enforce: true, Timeout: 2 * time.Minute, TimeoutUVD: 2 * time.Minute}
	server, err := wa.New(&wa.Config{
		RPID: input.RP, RPDisplayName: input.Site, RPOrigins: []string{input.Origin},
		AttestationPreference: protocol.PreferNoAttestation,
		AuthenticatorSelection: protocol.AuthenticatorSelection{
			ResidentKey:      protocol.ResidentKeyRequirementRequired,
			UserVerification: protocol.VerificationRequired,
		},
		Timeouts: wa.TimeoutsConfig{Login: timeout, Registration: timeout},
	})
	if err != nil {
		return nil
	}
	t := &ticket{rp: server, user: user, login: input.Login}
	var options any
	if input.Login {
		options, t.session, err = server.BeginLogin(user, wa.WithUserVerification(protocol.VerificationRequired))
	} else {
		parameters := []protocol.CredentialParameter{{Type: protocol.PublicKeyCredentialType, Algorithm: webauthncose.AlgES256}}
		options, t.session, err = server.BeginRegistration(user, wa.WithCredentialParameters(parameters),
			wa.WithResidentKeyRequirement(protocol.ResidentKeyRequirementRequired))
	}
	if err != nil || t.session == nil || t.session.Expires.IsZero() {
		return nil
	}
	encoded, err := json.Marshal(options)
	if err != nil {
		return nil
	}
	t.options = C.CString(string(encoded))
	return t
}

func (t *ticket) finish(data []byte) bool {
	if !utf8.Valid(data) || !json.Valid(data) || time.Now().After(t.session.Expires) {
		return false
	}
	var cred *wa.Credential
	var err error
	if t.login {
		response, parseErr := protocol.ParseCredentialRequestResponseBytes(data)
		if parseErr != nil || response.Response.CollectedClientData.Origin != t.rp.Config.RPOrigins[0] {
			return false
		}
		cred, err = t.rp.ValidateLogin(t.user, *t.session, response)
	} else {
		response, parseErr := protocol.ParseCredentialCreationResponseBytes(data)
		if parseErr != nil || response.Response.CollectedClientData.Origin != t.rp.Config.RPOrigins[0] ||
			response.Response.AttestationObject.Format != "none" {
			return false
		}
		cred, err = t.rp.CreateCredential(t.user, *t.session, response)
	}
	if err != nil || cred == nil || !cred.Flags.UserPresent || !cred.Flags.UserVerified ||
		cred.Authenticator.CloneWarning || len(cred.ID) == 0 || len(cred.ID) > 1023 {
		return false
	}
	encoded, err := json.Marshal(saved{Version: 1, RP: t.rp.Config.RPID, User: t.user.id, Credential: *cred})
	if err != nil || len(encoded) > 524288 {
		return false
	}
	t.record = C.CString(string(encoded))
	t.id = C.CString(base64.RawURLEncoding.EncodeToString(cred.ID))
	t.count = cred.Authenticator.SignCount
	return true
}

// A handle owns the session until the caller closes it. Go pointers never enter C memory.
//
//export xl_pk_begin
func xl_pk_begin(data *C.char, size C.size_t) (handle C.size_t) {
	defer func() {
		if recover() != nil {
			handle = 0
		}
	}()
	if data == nil || size == 0 || size > 1048576 {
		return 0
	}
	t := begin(C.GoBytes(unsafe.Pointer(data), C.int(size)))
	if t == nil {
		return 0
	}
	return C.size_t(cgo.NewHandle(t))
}

//export xl_pk_finish
func xl_pk_finish(handle C.size_t, data *C.char, size C.size_t) (ok C.int) {
	defer func() {
		if recover() != nil {
			ok = 0
		}
	}()
	t := cgo.Handle(handle).Value().(*ticket)
	if !t.used.CompareAndSwap(false, true) || data == nil || size == 0 || size > 262144 {
		return 0
	}
	if !t.finish(C.GoBytes(unsafe.Pointer(data), C.int(size))) {
		return 0
	}
	return 1
}

//export xl_pk_field
func xl_pk_field(handle C.size_t, which C.int) (out *C.char) {
	defer func() {
		if recover() != nil {
			out = nil
		}
	}()
	t := cgo.Handle(handle).Value().(*ticket)
	switch which {
	case 0:
		return t.options
	case 1:
		return t.record
	case 2:
		return t.id
	}
	return nil
}

//export xl_pk_count
func xl_pk_count(handle C.size_t) (count C.longlong) {
	defer func() {
		if recover() != nil {
			count = 0
		}
	}()
	return C.longlong(cgo.Handle(handle).Value().(*ticket).count)
}

//export xl_pk_close
func xl_pk_close(handle C.size_t) {
	defer func() { _ = recover() }()
	id := cgo.Handle(handle)
	t := id.Value().(*ticket)
	id.Delete()
	C.free(unsafe.Pointer(t.options))
	C.free(unsafe.Pointer(t.record))
	C.free(unsafe.Pointer(t.id))
}

func main() {}
