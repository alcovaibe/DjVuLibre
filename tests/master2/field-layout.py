#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Compare internal C++ object layouts with an ec464d8 source snapshot on GCC."""
import argparse
import difflib
import os
from pathlib import Path
import shlex
import subprocess
import tempfile

# Unchanged fields use one name. old=new also documents internal path changes.
FIELDS = {
    "DjVuToPS::Options": """
        format level orientation mode zoom color calibrate text gamma copies frame cropmarks
        bookletmode=booklet.mode bookletmax=booklet.max_pages bookletalign=booklet.alignment
        bookletfold=booklet.fold bookletxfold=booklet.fold_step""",
    "DataPool": """
        eof_flag=read_state.eof stop_flag=read_state.stop stop_blocked_flag=read_state.stop_blocked
        active_readers pool furl fstream class_stream_lock data data_lock block_list
        add_at=range.add_at start=range.start length=range.length
        readers_list=readers.list readers_lock=readers.lock triggers_list=triggers.list
        triggers_lock=triggers.lock trigger_lock=triggers.callback_lock""",
    "ZPCodec": """
        gbs bs encoding byte scount delay a code fence subend buffer nrun
        p=adaptation.p m=adaptation.m up=adaptation.up dn=adaptation.dn ffzt""",
    "JB2Dict::JB2Codec": """
        gzp cbfunc cbarg encoding cur_ncell bitcells=cells.bitcells gbitcells=cells.gbitcells
        leftcell=cells.leftcell gleftcell=cells.gleftcell rightcell=cells.rightcell
        grightcell=cells.grightcell refinementp=record.refinementp gotstartrecordp=record.gotstartrecordp
        dist_comment_byte=record.dist_comment_byte dist_comment_length=record.dist_comment_length
        dist_record_type=record.dist_record_type dist_match_index=record.dist_match_index
        dist_refinement_flag=record.dist_refinement_flag shape2lib lib2shape libinfo
        abs_loc_x=absolute.abs_loc_x abs_loc_y=absolute.abs_loc_y abs_size_x=absolute.abs_size_x
        abs_size_y=absolute.abs_size_y image_size_dist=absolute.image_size_dist
        inherited_shape_count_dist=absolute.inherited_shape_count_dist offset_type_dist
        rel_loc_x_current=relative.rel_loc_x_current rel_loc_x_last=relative.rel_loc_x_last
        rel_loc_y_current=relative.rel_loc_y_current rel_loc_y_last=relative.rel_loc_y_last
        rel_size_x=relative.rel_size_x rel_size_y=relative.rel_size_y
        last_bottom=placement.last_bottom last_left=placement.last_left last_right=placement.last_right
        last_row_bottom=placement.last_row_bottom last_row_left=placement.last_row_left
        image_columns=placement.image_columns image_rows=placement.image_rows
        short_list=placement.short_list short_list_pos=placement.short_list_pos
        bitdist=bitmap.bitdist cbitdist=bitmap.cbitdist""",
    "DjVuDocument": """
        init_url init_data_pool djvm_dir djvm_nav doc_type=properties.type
        needs_compression_flag=properties.needs_compression can_compress_flag=properties.can_compress
        needs_rename_flag=properties.needs_rename has_url_names=properties.has_url_names
        url_names_lock=properties.url_names_lock url_names=properties.url_names
        recover_errors verbose_eof init_started flags init_thread_flags cache=services.cache simple_port=services.simple_port
        djvm_dir0=legacy.directory ndir=legacy.navigation first_page_name=legacy.first_page_name
        ndir_file ufiles_list=pending.files ufiles_lock=pending.files_lock
        threqs_list=pending.thumbnails threqs_lock=pending.thumbnails_lock
        init_life_saver=worker.life_saver init_thr=worker.thread""",
    "DjVuFile": """
        info bg44 bgpm fgjb fgjd fgpm fgbc anno text meta dir description mimetype file_size
        url=state.source.url data_pool=state.source.data_pool inc_files_list=state.includes.files
        inc_files_lock=state.includes.lock anno_lock=state.anno_lock text_lock=state.text_lock
        meta_lock=state.meta_lock recover_errors=state.recover_errors verbose_eof=state.verbose_eof
        chunks_number=state.chunks_number initialized=state.initialized flags=state.flags
        decode_thread=state.decoder.thread decode_data_pool=state.decoder.data_pool
        decode_life_saver=state.decoder.life_saver simple_port=state.events.simple_port
        chunk_mon=state.events.chunk_mon finish_mon=state.events.finish_mon""",
    "DjVmNav": "class_lock=bookmarks.lock bookmark_list=bookmarks.entries",
    "DjVuNavDir": """
        lock baseURL page2name=pages.names name2page=lookup.by_name url2page=lookup.by_url""",
    "DjVmDir0": "name2file=files.by_name num2file=files.by_number.entries",
    "DjVuTXT": "textUTF8 page_zone",
    "DjVuTXT::Zone": "ztype rect text_start text_length children zone_parent",
    "IW44Image": "db_frac ymap cbmap crmap cslice cserial cbytes",
    "IWBitmap": "ycodec",
    "IWPixmap": "crcb_delay crcb_half ycodec cbcodec crcodec",
    "GMapPoly": "open points sides xx=xx.values yy=yy.values",
    "JB2Dict": "comment inherited_shapes inherited_dict shapes=local.shapes boxes=local.boxes",
    "JB2Image": "width height blits=blits.entries reproduce_old_bug",
    "MMRDecoder": """
        width height lineno striplineno rowsperstrip
        lineruns=runs.current glineruns=runs.current_storage
        prevruns=runs.previous gprevruns=runs.previous_storage
        src=input.src mrtable=input.mrtable wtable=input.wtable btable=input.btable""",
    "DjVuMemoryPort": "lock=bindings.lock map=bindings.map",
    "DjVuPortcaster": """
        map_lock=registry.lock route_map=registry.routes cont_map=registry.ports a2p_map=registry.aliases""",
    "DjVmDir": """
        class_lock files_list page2file=indexes.pages name2file=indexes.by_name id2file=indexes.by_id""",
    "DjVuPalette": "colordata mask hist=hist.entries palette pmap=pmap.entries",
    "DjVuDocEditor": "",  # Derived type, check total size and alignment.
}


# Only these types had protected fields regrouped. DjVuFile::state also
# holds private decoder and event data that must stay hidden from subclasses.
FILE_PROTECTED = set("""
    url data_pool inc_files_list inc_files_lock anno_lock text_lock meta_lock
    recover_errors verbose_eof chunks_number
""".split())


def protected_paths():
    for name in ("ZPCodec", "JB2Dict::JB2Codec", "DjVuDocument", "DjVuFile"):
        for pair in FIELDS[name].split():
            old, _, new = pair.partition("=")
            if new and (name != "DjVuFile" or old in FILE_PROTECTED):
                yield name, old, new


def includes():
    yield '#include "config.h"'
    # IWBitmap and IWPixmap have definitions only in the implementation view.
    yield '#define IW44IMAGE_IMPLIMENTATION'
    for header in ("IW44Image", "DjVuText", "DjVuToPS", "DataPool", "JB2Image", "ZPCodec", "DjVuDocEditor", "DjVuFile",
                   "DjVmNav", "DjVuNavDir", "DjVmDir0", "MMRDecoder", "GMapAreas",
                   "DjVuPort", "DjVuPalette", "DjVmDir"):
        yield f'#include "{header}.h"'


def check_subclasses(source, build, current):
    # Compile as ordinary clients, with the compiler enforcing access control.
    lines = list(includes())
    for name in dict.fromkeys(name for name, _, _ in protected_paths()):
        lines.append(f"struct Check{name.split('::')[-1]} : public {name} {{")
        lines.append("  void check_paths() {")
        for owner, old, new in protected_paths():
            if name == owner:
                lines.append(f"    (void)sizeof(this->{new if current else old});")
        lines.extend(["  }", "};"])
    cmd = [*shlex.split(os.environ.get("CXX", "g++")), "-std=c++11", "-DHAVE_CONFIG_H",
           "-I", build, "-I", source / "libdjvu", *shlex.split(os.environ.get("CPPFLAGS", "")),
           "-fsyntax-only", "-x", "c++", "-"]
    subprocess.run(cmd, input="\n".join(lines), text=True, check=True)


def probe(current):
    yield from includes()
    yield '#include <stdio.h>'
    yield 'int main() {'
    for name, fields in FIELDS.items():
        yield f'printf("{name} %zu %zu\\n", sizeof({name}), alignof({name}));'
        for pair in fields.split():
            old, _, new = pair.partition("=")
            member = new if current and new else old
            yield (f'printf("{name}::{old} %zu %zu\\n", __builtin_offsetof({name}, {member}), '
                   f'sizeof((({name}*)0)->{member}));')
    yield '}'


def measure(source, build, current):
    # Only this throwaway probe needs GCC access to non-public members.
    with tempfile.TemporaryDirectory() as work:
        exe = Path(work) / "layout"
        cmd = [*shlex.split(os.environ.get("CXX", "g++")), "-std=c++11", "-DHAVE_CONFIG_H",
               "-O2", "-ffunction-sections", "-fdata-sections", "-Wl,--gc-sections",
               "-I", build, "-I", source / "libdjvu", *shlex.split(os.environ.get("CPPFLAGS", "")),
               "-fno-access-control", "-Wno-invalid-offsetof", "-x", "c++", "-", "-o", exe]
        subprocess.run(cmd, input="\n".join(probe(current)), text=True, check=True)
        return subprocess.check_output([exe], text=True).splitlines(keepends=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--paths", action="store_true", help="list protected member path changes")
    parser.add_argument("baseline", type=Path, nargs="?", help="ec464d8 source tree")
    parser.add_argument("build", type=Path, nargs="?", help="configured build directory")
    args = parser.parse_args()
    if args.paths:
        for name, old, new in protected_paths():
            print(f"{name}::{old} -> {new}")
        raise SystemExit(0)
    if not args.baseline or not args.build:
        parser.error("provide both baseline and build, or use --paths")
    source = Path(__file__).resolve().parents[2]
    check_subclasses(args.baseline, args.build, False)
    check_subclasses(source, args.build, True)
    print(f"PASS {sum(1 for _ in protected_paths())} protected paths in C++11 subclasses")
    before = measure(args.baseline, args.build, False)
    after = measure(source, args.build, True)
    if before != after:
        raise SystemExit("".join(difflib.unified_diff(before, after, "baseline", "current")))
    for name, fields in FIELDS.items():
        line = next(row for row in after if row.startswith(name + " "))
        _, size, alignment = line.split()
        print(f"PASS {name}: size {size}, alignment {alignment}, {len(fields.split())} fields")
