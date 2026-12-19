#!/usr/bin/env python3
"""Build ordinary target ELF objects for fixed language/TCC units; no embedded catalogs.

Objects are target/compiler/profile bound. Trimmed XRT profiles match exact
generated translation units. Other module sets keep their own fine-grained build.
"""
from __future__ import annotations
import argparse, hashlib, json, os, re, shutil, subprocess, struct
from pathlib import Path
from runtime_layout import runtime_directory, source_directories


def run(command, root):
    p = subprocess.run([str(x) for x in command], cwd=root, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    if p.returncode:
        raise RuntimeError(" ".join(map(str, command))+"\n"+p.stdout.decode("utf-8", "replace"))


def trimmed_recipes(root):
    # The generator emits LF in memory even on a CRLF checkout.
    return {path.name: path.read_text(encoding="utf-8").encode("utf-8")
            for path in sorted((root / "tools/xrt-profiles").glob("*.c"))}


def validate_trimmed_profiles(root, manifest):
    """Recipes live outside the normal C source inventory. Check them on reuse."""
    validate_typed_async_profiles(root, manifest)
    prefix = "__xl_objects/trimmed-native/"
    entries = [row for row in manifest["objects"]
               if row["virtual"].startswith(prefix) or "recipeSha256" in row]
    if not entries:  # Legacy catalogs and targets without these profiles.
        return
    expected = {name: hashlib.sha256(data).hexdigest() for name, data in trimmed_recipes(root).items()}
    for row in entries:
        digest = expected.pop(row.get("recipe"), None)
        if (not digest or manifest["target"] != "win64" or row.get("product") != "xrt"
                or row.get("recipeSha256") != digest or row["virtual"] != prefix + digest + ".o"):
            raise ValueError("stale or mislabeled trimmed XRT object: " + row["virtual"])
    if expected:
        raise ValueError("missing trimmed XRT objects: " + ", ".join(expected))


def compile_trimmed_profiles(root, cc, dist, out):
    """Build plain executable objects with the catalog's actual implementation headers."""
    if os.name != "nt":
        return []
    directory = out / "trimmed-native"
    sdk = directory / "__xl_runtime"
    sdk.mkdir(parents=True, exist_ok=True)
    for path in ("lib/xrt/xrt.h", "lib/xruntime/xruntime.h", "lib/xruntime/xruntime_features.h"):
        shutil.copyfile(root / path, sdk / Path(path).name)
    # Relative filenames keep __FILE__ assertions stable across build roots.
    flags = ["-B" + str(dist), "-std=c11", "-D_CRT_SECURE_NO_WARNINGS", "-I."]
    rows = []
    for recipe, source in trimmed_recipes(root).items():
        digest = hashlib.sha256(source).hexdigest()
        unit = directory / recipe
        unit.write_bytes(source)
        obj = unit.with_suffix(".o")
        run([cc, *flags, "-c", unit.name, "-o", obj.name], directory)
        symbols = defined_symbols(obj)
        if "xrtFree" not in symbols or any(s.startswith("xl6") for s in symbols):
            raise RuntimeError(f"invalid trimmed XRT product: {recipe}")
        rows.append(dict(product="xrt", virtual=f"__xl_objects/trimmed-native/{digest}.o",
                         source=str(obj), bytes=obj.stat().st_size,
                         sha256=hashlib.sha256(obj.read_bytes()).hexdigest(),
                         recipe=recipe, recipeSha256=digest, compileFlags=flags))
    return rows


def source_fingerprint(root):
    inputs=sorted({p for folder in source_directories(root) for p in folder.rglob("*") if p.is_file() and p.suffix in (".c",".h",".inc",".def")})
    digest=hashlib.sha256()
    for p in inputs:digest.update(p.relative_to(root).as_posix().encode());digest.update(hashlib.sha256(p.read_bytes()).digest())
    return digest.hexdigest()


def source_dependencies(root, source):
    visited=set();todo=[root/source]
    while todo:
        # Keep the declared package path, as the compiler does. Resolving a
        # directory junction would turn an installed SDK include into an
        # unrelated external source name. Normalize '..' and require lexical
        # containment before reading; the fingerprint still hashes file bytes.
        path=Path(os.path.abspath(todo.pop()))
        path.relative_to(root)
        if path in visited:continue
        visited.add(path)
        text=path.read_text(encoding="utf-8")
        for name in re.findall(r'^\s*#\s*include\s*["<]([^">\n]+\.c)[">]',text,re.M):
            candidates=[path.parent/name,root/name,root/"src"/name,runtime_directory(root)/name]
            found=next((p for p in candidates if p.is_file()),None)
            if found is not None:todo.append(found)
    h=hashlib.sha256()
    for path in sorted(visited):
        h.update(path.relative_to(root).as_posix().encode()+b"\0"+hashlib.sha256(path.read_bytes()).digest())
    return h.hexdigest()


def defined_symbols(path):
    data=path.read_bytes()
    if data[:6] != b"\x7fELF\x02\x01" or struct.unpack_from("<H", data, 18)[0] != 62:
        raise RuntimeError("expected target ELF64 object: "+str(path))
    offset=struct.unpack_from("<Q",data,40)[0]
    stride,count=struct.unpack_from("<HH",data,58)
    sections=[struct.unpack_from("<IIQQQQIIQQ",data,offset+i*stride) for i in range(count)]
    names=set()
    for section in sections:
        if section[1] != 2:continue
        strings=sections[section[6]]
        table=data[strings[4]:strings[4]+strings[5]]
        for at in range(section[4],section[4]+section[5],section[9]):
            name,info,other,index,value,size=struct.unpack_from("<IBBHQQ",data,at)
            if index and info>>4==1:
                end=table.index(0,name);names.add(table[name:end].decode("utf-8","replace"))
    return names


def validate_embedded_source_rosters(arrays, components):
    """The host-entry and resident catalogs must load each implementation once.

    Producer-side object deduplication alone cannot fix duplicate consumer loads,
    especially when host-entry and resident objects use different ABI profiles.
    """
    owners={};conflicts=[]
    for owner, sources in [*arrays.items(), ('residentComponents', components)]:
        for source in sources:
            if source in owners:conflicts.append(source)
            else:owners[source]=owner
    if conflicts:
        raise ValueError('Duplicate embedded implementation source: '+', '.join(sorted(set(conflicts))))


def component_sources(text):
    """Separate complete C initializers, including nested dependency arrays.

    Native-side components share the final selected implementation TU. An
    independently compiled, empty object for one would falsely look deployable.
    """
    fixed,placed=[],[]
    depth=0;quoted=False;escaped=False;start=None
    for i,ch in enumerate(text):
        if quoted:
            if escaped:escaped=False
            elif ch=='\\':escaped=True
            elif ch=='"':quoted=False
            continue
        if ch=='"':quoted=True;continue
        if ch=='{':
            depth+=1
            if depth==2:start=i
        elif ch=='}':
            if depth==2:
                row=text[start:i+1]
                match=re.match(r'\{\s*"(src/[^"\n]+\.c)"',row)
                if not match:raise RuntimeError('Unrecognized runtime component initializer')
                group=placed if 'XL6_ARTIFACT_RUNTIME_IN_XRT_TRANSLATION_UNIT' in row else fixed
                group.append(match[1])
            depth-=1
    if depth or quoted:raise RuntimeError('Incomplete runtime component catalog')
    validate_embedded_source_rosters({}, fixed)
    return list(dict.fromkeys(fixed)),list(dict.fromkeys(placed))


TYPED_FLAGS = {
    "typed-async": ["-DXL6_TYPED_ASYNC"],
    "typed-generator": ["-DXL6_TYPED_ASYNC", "-DXL6_CAPTURE_NO_FUTURE"],
    "typed-bytes": ["-DXL6_BYTE_OWNERS"],
}


def typed_async_profiles(root, components):
    catalog = (root / "src/compile/xl6_typed_async.inc").read_text(encoding="utf-8")
    entries = re.findall(r'^XL6_TYPED_ASYNC_OBJECT\((\w+),\s*"([^"]+)"', catalog, re.M)
    units = [path for _, path in entries]
    captures = [path for name, path in entries if name == "CAPTURE"]
    owners = [path for name, path in entries if name == "OWNERSHIP_CATALOG"]
    if (len(captures) != 1 or len(owners) != 1 or len(units) != catalog.count("XL6_TYPED_ASYNC_OBJECT(")
            or len(set(units)) != len(units) or not set(units) <= set(components)):
        raise ValueError("Invalid typed async object catalog")
    return {"typed-async": units, "typed-generator": captures, "typed-bytes": owners}


def validate_typed_async_profiles(root, manifest):
    """A missing or normal-ABI object here would break static async linkage."""
    normal = "__xl_objects/static-compiler/"
    typed = tuple("__xl_objects/" + name + "/" for name in TYPED_FLAGS)
    rows = manifest["objects"]
    entries = [row for row in rows if row["virtual"].startswith(typed)]
    if not entries and not (root / "src/compile/xl6_typed_async.inc").exists():
        return  # Older source trees without the private executable policy.
    components = {row["virtual"][len(normal):-2] for row in rows
                  if row["virtual"].startswith(normal) and row["virtual"].endswith(".c.o")}
    expected = {"__xl_objects/" + profile + "/" + source + ".o": TYPED_FLAGS[profile]
                for profile, sources in typed_async_profiles(root, components).items() for source in sources}
    defines = {flag for flags in TYPED_FLAGS.values() for flag in flags}
    for row in entries:
        flags = expected.pop(row["virtual"], None)
        if (not flags or row.get("product") == "xrt" or (manifest.get("schema") == 2 and
                defines.intersection(row.get("compileFlags", [])) != set(flags))):
            raise ValueError("Invalid typed async object: " + row["virtual"])
    if expected:
        raise ValueError("Missing typed async objects: " + ", ".join(sorted(expected)))


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--root", type=Path, required=True)
    ap.add_argument("--tcc", type=Path, required=True)
    ap.add_argument("--tcc-dist", type=Path, required=True)
    ap.add_argument("--output", type=Path, required=True)
    ap.add_argument("--triplet", default="")
    ap.add_argument("--native-cc", type=Path, help="Qualified Linux ELF producer with -O2; Windows serialized compiler/runtime profiles use TCC")
    args=ap.parse_args();root=args.root.resolve();out=args.output.resolve();out.mkdir(parents=True,exist_ok=True)
    cc=args.tcc.resolve();dist=args.tcc_dist.resolve()
    if args.native_cc and os.name == "nt":
        ap.error("Windows serialized compiler/runtime profiles require the TCC producer; external native COFF archives have a separate qualification")
    native_cc=args.native_cc.resolve() if args.native_cc else cc
    target="win64" if os.name=="nt" else "linux-x86_64"
    common=["-B"+str(dist),"-std=c11","-ffunction-sections","-fdata-sections","-D_CRT_SECURE_NO_WARNINGS","-DXL_STATIC_TCC","-DXL6_COMPILER_SOURCE_VFS",
        "-I.","-Isrc","-I"+str(runtime_directory(root)),"-I"+str(runtime_directory(root)/"include"),"-Ilib/tcc","-Ilib/lzma"]
    if os.name=="nt":common += ["-DCONFIG_TCC_STATIC","-I"+str(dist/"include")]
    else:common += ["-D_GNU_SOURCE","-fPIC"]
    if args.triplet:
        common += ['-DCONFIG_TRIPLET="'+args.triplet+'"','-DXL6_TCC_CONFIGURED_TRIPLET="'+args.triplet+'"']
    api=(root/"src/api/xl_api.c").read_text(encoding="utf-8")
    arrays={name:re.findall(r'"([^"\n]+\.c)"',re.search(r'static const char\* '+name+r'\[\] = \{(.*?)\};',api,re.S)[1]) for name in ("runtimeSources","compilerSources")}
    catalog=out/"components.i"
    run([cc,*common,"-DXL_STATIC_EMBED","-E","src/compile/xl6_compile_unit.c","-o",catalog],root)
    text=catalog.read_text(encoding="utf-8",errors="replace");text=text[text.index("static const XL6_ArtifactRuntimeComponent xl6ArtifactComponents[]"):];text=text[:text.index("_Static_assert")]
    while re.search(r'"\s+"',text):text=re.sub(r'"\s+"',"",text)
    components,placed_components=component_sources(text)
    validate_embedded_source_rosters(arrays, components)
    assert len(components)>1000,"expanded artifact catalog is incomplete"
    tcc_sources=["lib/tcc/libtcc.c","lib/tcc/tcctools.c","lib/tcc/tcc_builtin_vfs.c","lib/lzma/LzmaDec.c","src/api/xl_tcc_standalone_env.c"]
    if os.name=="nt":tcc_sources.append("lib/tcc/tcc_utf8_io.c")
    # GCC -B also changes its system include search. TCC's SDK headers are
    # compiler-specific, so the native producer uses its own host headers.
    native_common=([flag for flag in common if not flag.startswith("-B")]+["-O2"]
                   if args.native_cc else common)
    system_hash=hashlib.sha256()
    if args.native_cc:
        native_env=dict(os.environ, LC_ALL="C")
        system_hash.update(subprocess.check_output([str(native_cc), "--version"], env=native_env))
        system_hash.update(subprocess.check_output([str(native_cc), "-dumpmachine"], env=native_env))
        search=subprocess.run([str(native_cc), "-E", "-v", "-x", "c", "-"], input=b"",
                              capture_output=True, check=True, env=native_env).stderr.decode("utf-8")
        search=search.split("#include <...> search starts here:")[1].split("End of search list.")[0]
        headers={path.resolve() for line in search.splitlines() if line.strip()
                 for path in Path(line.strip()).rglob("*.h") if path.is_file()}
        for path in sorted(headers):
            system_hash.update(str(path).encode()+b"\0"+hashlib.sha256(path.read_bytes()).digest())
    source_hash=source_fingerprint(root)
    header_hash=hashlib.sha256()
    for folder in source_directories(root):
        for path in sorted(folder.rglob("*")):
            if path.is_file() and path.suffix in (".h",".inc",".def"):
                header_hash.update(path.relative_to(root).as_posix().encode()+b"\0"+hashlib.sha256(path.read_bytes()).digest())
    sdk=hashlib.sha256()
    for path in sorted((dist/"include").rglob("*")):
        if path.is_file():sdk.update(path.relative_to(dist).as_posix().encode()+b"\0"+hashlib.sha256(path.read_bytes()).digest())
    fingerprint=dict(schema=1,sdk=sdk.hexdigest(),target=target,tcc=hashlib.sha256(cc.read_bytes()).hexdigest(),sources=source_hash,
        producer=hashlib.sha256(Path(__file__).read_bytes()).hexdigest(),
        runtimeLayout=hashlib.sha256(Path(__file__).with_name('runtime_layout.py').read_bytes()).hexdigest(),
        nativeCompiler=hashlib.sha256(native_cc.read_bytes()).hexdigest(),
        nativeSystemHeaders=system_hash.hexdigest(),flags=native_common)
    signature=hashlib.sha256(json.dumps(fingerprint,sort_keys=True).encode()).hexdigest()
    prior=out/"manifest.json"
    old=json.loads(prior.read_text(encoding="utf-8")) if prior.exists() else {}
    rows=[];reused=0
    for shared in (False,True):
        for compiler in (True,False):
            profile=("shared" if shared else "static")+("-compiler" if compiler else "-runtime")
            # Resident components have one internal/static ABI in all hosts.
            # Only public host entry units vary by DLL/runtime/compiler profile.
            units=list(dict.fromkeys([*arrays["runtimeSources"],*arrays["compilerSources"]] if compiler else arrays["runtimeSources"]))
            if not shared and compiler:units+=components
            if compiler:units+=tcc_sources
            units=list(dict.fromkeys(units))
            flags=native_common+(["-DXL_BUILD_DLL","-DLIBTCC_AS_DLL"] if shared else ["-DXL_STATIC_EMBED"])
            if not compiler:flags += ["-DXL_RUNTIME_ONLY_DLL","-DXL_RUNTIME_ONLY_API"]
            profiles=[(profile,units,flags)]
            if not shared and compiler:
                for name, sources in typed_async_profiles(root, components).items():
                    profiles.append((name, sources, flags + TYPED_FLAGS[name]))
            for object_profile, sources, object_flags in profiles:
                cache_base=json.dumps(dict(version=3,nativeCompiler=fingerprint["nativeCompiler"],nativeSystemHeaders=fingerprint["nativeSystemHeaders"],headers=header_hash.hexdigest(),sdk=sdk.hexdigest(),tcc=fingerprint["tcc"],flags=object_flags),sort_keys=True)
                for source in sources:
                    profile_signature=hashlib.sha256((cache_base+source_dependencies(root,source)).encode()).hexdigest()
                    dest=out/object_profile/(source+".o");dest.parent.mkdir(parents=True,exist_ok=True)
                    key=Path(str(dest)+".key")
                    if dest.exists() and key.exists() and key.read_text()==profile_signature+":"+hashlib.sha256(dest.read_bytes()).hexdigest():reused+=1
                    else:
                        run([native_cc,*object_flags,"-c",source,"-o",dest],root)
                        key.write_text(profile_signature+":"+hashlib.sha256(dest.read_bytes()).hexdigest())
                    rows.append(dict(virtual="__xl_objects/"+object_profile+"/"+source+".o",source=str(dest),sha256=hashlib.sha256(dest.read_bytes()).hexdigest(),bytes=dest.stat().st_size))
                print(object_profile+": "+str(len(sources))+" objects",flush=True)
    # Windows DLLs use the same private worker retirement gate as trimmed
    # builds. Keep it local to the XRT implementation translation unit.
    native_source=out/"xrt_impl.c"
    native_source.write_text("""\
__attribute__((weak)) unsigned int __mzerosf=0x80000000u;
__attribute__((weak)) unsigned long long __mzerodf=0x8000000000000000ull;
#if defined(_WIN32) && defined(XL6_BUILD_SHARED)
struct xerror;
__declspec(dllexport) void xrtErrorFree(struct xerror*);
#endif
#define XRT_MODULE_ALL
#define XRUNTIME_MODULE_ALL
#include "lib/xruntime/xruntime_features.h"
#if defined(_WIN32) && defined(XL6_BUILD_SHARED)
#include "src/runtime/xl6_shared_threads.h"
#endif
#define XRT_IMPLEMENTATION
#include "lib/xrt/xrt.h"
#if defined(_WIN32) && defined(XL6_BUILD_SHARED) && defined(XRT_FEATURE_THREAD)
#undef CreateThread
#endif
#define XRUNTIME_IMPLEMENTATION
#include "lib/xruntime/xruntime.h"
""", encoding="utf-8")
    native_objects=[]
    for shared in (False,True):
        profile="shared-native" if shared else "static-native"
        native_object=out/(profile+".o")
        native_flags=native_common+["-DXL_STATIC_EMBED"]+(["-DXL6_BUILD_SHARED"] if shared else [])
        # TCC links these objects without libgcc. Native 128-bit division can
        # emit __udivmodti4 even for decimal formatting. Keep native multiply.
        if args.native_cc:
            native_flags.append("-DXRT_INT128_FORCE_PORTABLE_DIVISION")
        run([native_cc,*native_flags,"-c",native_source,"-o",native_object],root)
        native_objects.append(native_object)
        rows.append(dict(product="xrt",virtual="__xl_objects/"+profile+"/xrt.o",source=str(native_object),sha256=hashlib.sha256(native_object.read_bytes()).hexdigest(),bytes=native_object.stat().st_size))
    rows.extend(compile_trimmed_profiles(root, cc, dist, out))
    from gen_xrt_symbol_table import _api_names
    expected=set(_api_names(root/"lib/xrt/xrt.h"))|set(_api_names(root/"lib/xruntime/xruntime.h"))
    for native_object in native_objects:
        native=defined_symbols(native_object)
        private = {"xl6SharedWorkersRetireV1"} if target == "win64" and native_object.stem == "shared-native" else set()
        if not expected <= native or {name for name in native if name.startswith("xl6")} != private:
            raise RuntimeError("precompiled native product ownership is incomplete or contains a language facade")
    checked=set()
    for row in rows:
        if row.get("product")=="xrt" or row["sha256"] in checked:continue
        checked.add(row["sha256"])
        overlap=expected & defined_symbols(Path(row["source"]))
        if overlap:raise RuntimeError("duplicate XRT implementation in "+row["virtual"]+": "+str(sorted(overlap)[:3]))
    if source_fingerprint(root)!=source_hash:
        raise RuntimeError("producer sources changed during precompilation; retry on a stable tree")
    prior.write_text(json.dumps(dict(**fingerprint,signature=signature,components=len(components),
        nativeTranslationUnitSources=placed_components,objects=rows),indent=2)+"\n",encoding="utf-8")
    print("precompiled "+str(len(rows))+" objects ("+str(reused)+" unchanged)")

if __name__=="__main__":main()
