"""Check all xlang examples in one assembled 15-library tree and optionally run offline demos."""

import argparse
from concurrent.futures import ThreadPoolExecutor
from hashlib import sha256
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

if __package__:
    from .check_extlib_parity_progress import PACKAGES
    from .check_native_extlib import JIEBA_SEARCH_TRACE
else:
    from check_extlib_parity_progress import PACKAGES
    from check_native_extlib import JIEBA_SEARCH_TRACE


# Explicit allowlist. Never infer that an example is offline from its name
# or the absence of connection environment variables.
OFFLINE = {
    'sciter': {'packing_strip': 'Packed 120 / 160 pixels',
               'shelf_lights': 'Shelf B restocked: 32 green pixels'},
    'webview': {'shipping_fee': 'Shipping fee 840 fen'},
    'glad': {'renderer_plan': 'Renderer SDK inventory ready'},
    'mysql': {'batch_tags': 'Receiving B-14\nPacking B-15',
              'terminal_plugins': 'Terminal ready pvio_socket tracing off',
              'socket_driver': 'Shipping terminal socket driver pvio_socket 1.0.0',
              'archive_commits': 'XID records 1 resume at 157',
              'audit_orders': 'Verified order commits 1 resume at 157',
              'resume_orders': 'Order log orders.000012 resumes at 58',
              'parcel_labels': 'Parcel B5 23 units 2 cartons',
              'label_workers': 'Label limits 240 local 60 international',
              'driver_profile': '64 labels fit the initial client buffer',
              'pick_ticket': 'A17 24 units no note',
              'label_payload': '32 labels, 128 bytes each, marker 00E7AC94'},
    'freetype': {
        'attachment': 'FreeType attachment example ok',
        'bitmap': 'FreeType bitmap example ok',
        'cache': 'FreeType cache example ok',
        'color': 'FreeType color example ok',
        'computations': 'FreeType computations example ok',
        'face': 'FreeType face example ok',
        'glyph': 'FreeType rendered a glyph',
        'glyph_image': 'FreeType glyph image example ok',
        'receipt_width': 'Receipt AVA uses 1920 font units',
        'font_slice': 'FreeType rendered A from an asset slice',
        'glyph_source': 'A outline at 16 px',
        'font_menu': 'FreeType compared two font menu labels',
        'label_weight': 'FreeType compared label weights',
        'atlas_stroke': 'FreeType two-pixel atlas stroke ready',
        'price_label': 'FreeType measured four label sizes',
        'backup_font': 'FreeType rendered label with backup font',
        'font_budget': 'FreeType label fits in 4 MiB',
        'label_spacing': 'AV fits with kerning: 41 px -> 38 px',
        'lcd': 'FreeType LCD example ok',
        'metadata': 'FreeType driver metadata example ok',
        'metrics': 'FreeType glyph metrics example ok',
        'outline': 'FreeType outline example ok',
        'raster': 'FreeType raster example ok',
        'sfnt': 'FreeType sfnt example ok',
        'sizes': 'FreeType multiple sizes example ok',
        'stroker': 'FreeType stroker example ok',
        'svg': 'FreeType SVG document example ok',
        'svg_hooks': 'FreeType SVG hook example ok',
        'synthesis': 'FreeType synthetic styles ok',
        'variation': 'FreeType variation example ok',
    },
    'imgui': {
        'command': 'Command status',
        'frame': 'ImGui frame ok',
        'confirm_dispatch': 'Shipped 2048 once, A17 remaining 18',
        'recount': 'A17 counted 25 adjustment 7',
        'carton': 'Carton 40 30 15 cm 18000 cm3',
        'dispatch_menu': 'Saved once: Dock 3 / Route B / 12 parcels',
        'packing_layout': 'Packing station restored at 48,70 size 360x220',
        'paste_order': 'Received 订单-2048',
        'preview_size': 'Preview 480 x 270',
        'product_picker': 'Lighting-10042',
        'lane_pick': 'Picked express lane',
        'label_clip': 'Label clip 320x90 at 24,40',
        'price_fit': 'Price label $1,249.95 at 26 px',
        'zone_sign': 'Signs A B C and aisle numbers ready',
        'bin_label': 'Shelf labels A-17 through D-17 ready',
        'aisle_sign': 'A and C use the sign face',
        'zone_font': 'Zone font covers A B C, missing D',
        'shipping_labels': '3 orders, 6 labels',
        'backlog_order': 'C12 first, 6 parts missing',
        'dispatch_columns': 'Loading 20 cartons for 3 orders',
        'receiving_grid': 'Request 4 missing units',
        'handling_note': 'B-74 fits the wide handling card',
        'packing_rows': 'PK-42 packed 9 units',
        'cold_storage': '3 bins ready, 2 on temperature hold',
        'light_panel': 'Lamp RGB 160 255 80 drive 495 over limit 480',
        'weight_window': 'Accepted 3 of 5 cartons between 480 and 530 g',
        'station_colors': 'Station B03 ready RGB 0 255 0 opacity 75%',
        'dock_history': 'Last 20 min 108 accepted, 4 damaged',
        'dock_load': 'Dock 3 8 pallets 144 trays',
        'draw_timeline': 'Packing list body uses more triangles than its heading',
        'loading_bay': 'Gate 3 to dock B, 4 segments around one obstacle',
        'packing_proof': 'Packing label N12-0042 has 8 inked glyphs',
        'release_load': 'Truck N12 released with 12 seals',
        'locate_carton': 'Carton 37 ready for inspection',
        'load_pages': 'N12 ready 3 crates 17 kg',
        'shipment_tree': 'Visible cargo: 2 cartons, 12 kg',
        'controller_monitor': 'Steering 50%, throttle 75%',
        'widgets': 'ImGui widgets ok',
        'work_note': 'Packing checklist expanded',
    },
    'jieba': {
        'cut': 'Jieba cut ok',
        'dictionary': 'Jieba dictionary example ok',
        'intake_report': 'Rejected row 3, loaded 2 terms',
        'term_intake': 'Supplier terms accepted 2, oversized 1',
        'dispatch_terms': 'Dispatch 冷链直送 express indexed',
        'unit_labels': 'A17 carton / B05 crate / C12 insulated',
        'scan_fields': 'A-17 005 units n v',
        'dictionary_review': '3 entries, 2 tagged, 1 weighted',
        'highlights': '长江大桥 / 南京市 / 长江',
        'index_text': 'Jieba indexing ok',
        'search_trace': JIEBA_SEARCH_TRACE,
        'weight_update': 'Cold chain weights updated',
        'ticket_keywords': '超温报警 / 配送站点',
        'route_rules': '冷链专线 -> 华东干线 -> 全国干线',
        'import_terms': 'Loaded 2 dispatch terms',
        'bin_code': 'Aisle A17 slot 32, weight 17.32',
        'route_snapshot': 'Active shift kept rush orders, next shift reloaded',
        'route_terms': '冷链 / 配送 -> 冷链配送',
        'segments': 'Jieba shared segments example ok',
        'taxonomy': '鲜苹果\nApple\n台式机',
    },
    'leveldb': {
        'background': 'leveldb background ok',
        'receiving_log': 'Logged B17 receipt for 24 units',
        'stock_review': 'A17 stock 24, update blocked',
        'basic': 'leveldb persistence ok',
        'batch_budget': 'leveldb batch budget ok',
        'catalog_filter': 'leveldb catalog filter ok',
        'dependencies': 'leveldb dependencies ok',
        'environment': 'leveldb environment ok',
        'iterators': 'leveldb iterators ok',
        'maintenance': 'leveldb maintenance ok',
        'optional_note': 'Customer note: inherited, hidden, custom, reset',
        'preview': 'leveldb preview ok',
        'response_cache': 'leveldb response cache ok',
        'snapshot': 'leveldb snapshot ok',
        'start_catalog': 'Catalog initialized once, revision 1',
        'index_route': 'Separator aisle/B left 2 right 3',
        'warehouse_cache': 'Aisle 7 holds 48 units, second read hit cache',
        'inventory_audit': 'Bin A7 held 48 units, edit refused',
        'inventory_note': 'B17 24 units saved once',
        'stock_handoff': 'Stock 48, lock released',
        'price_table': 'Milk 190, tea 240 cents',
        'dispatch_trace': 'N12 ready 1 earlier record dropped',
        'bin_audit': 'N12 2 lots 23 crates',
        'decode_manifest': 'B03 moved from D8 to D4',
        'bin_lookup': 'Pick B03 from C2',
        'shelf_index': 'B018 is on shelf C2',
        'scan_manifest': 'B017 dispatched, B018 in bin B2',
        'shipment_journal': 'Journal saved B017 and B018',
        'recover_records': 'Recovered 2 records, skipped 2 bytes',
        'join_labels': 'Combined 2 warehouse labels',
        'restock_table': 'Previous catalog has 18 tea packs',
        'table': 'leveldb table ok',
        'tenant_keys': 'leveldb tenant keys ok',
    },
    'libusb': {
        'audio_dropouts': 'Audio stream lost 1 packet, 336 usable bytes',
        'languages': '1033: Sensor\n2052: 传感器',
    },
    'mongodb': {
        'warehouse_uri': 'warehouse stock-check 1500',
        'bson': 'MongoDB BSON example ok',
        'handoff_delay': 'B-17 late by 2375 ms',
        'packing_slip': 'Pack A17 x 24',
        'shelf_preview': 'B17 shelf preview fits 8 bytes',
        'inspection_fields': 'A17 passed at 4 C after 1 retry',
        'shelf_code': 'Shelf A17-0042 fits after resizing to 9 bytes',
        'import_fallback': 'Imported backup order 41 then current order 42',
        'api_profile': 'Importer checks deprecations, preview uses server default',
        'retry_budget': 'Dispatch deferred after driver retry',
        'dispatch_label': 'Dispatch B07 to North, 18 units, 2 boxes',
        'shift_handoff': 'Two shifts, 18 units in 32 BSON bytes',
        'parcel_buffer': 'N12 parcel 18 units',
        'scan_batch': 'Loaded 3 scans with 42 items',
        'handover': 'Handover B07 18 cartons rejected 2',
        'scale_slots': 'Missing slot retried, total grams 1250',
        'last_manifest': 'Last manifest 17 cartons rejected 1',
        'scan_counter': 'Scanner sequence 9007199254740993 buffer 32',
        'bson_batches': '5 records in 3 batches',
        'resume_import': 'A17 received 18 after resume',
        'pick_list': 'P24 2 bins 11 units',
        'label_scan': 'A17 label 12 pixels 7 marked',
        'dispatch_packet': 'Ship 18 packs of N12',
        'scale_alerts': 'Scale warning A17 load 95%',
        'batch_relay': 'A17 2 parcels 550 grams',
        'scan_relay': 'A17 received 18 units',
        'merge_scans': 'A17 2 scans 18 units',
        'scan_lot': 'Lot 0042 price 12.50',
        'dispatch_identity': 'Dispatch OIDC configured without requesting a credential',
        'reconcile_scans': 'Carton B17 short by 3 units after 3 scans',
        'resume_labels': 'Print 3 labels from position 1',
        'sensor_packet': 'Recheck channel 12 at packet 258',
        'pick_routes': 'Zone B plans for servers 3 x 12, 8 x 6',
        'secure_dispatch': 'Dispatch requires TLS, checkout budget 750 ms',
        'dispatch_gate': 'D-17 held for retry, gateway rejected TLS',
        'close_manifest': 'D4 dispatched 28 units, 64 bytes retained for D5',
        'count_receipts': 'Receipt audit 16 available 2 damaged',
        'shipment_channel': '1 shipment queued for a reserved channel',
        'worker_snapshot': '11 labels from saved order batch',
        'scan_dispatches': '2 ready, 1250 grams, 1 held',
        'receive_pipe': '2 deliveries, 17 units, 2 rejected',
        'retry_review': 'Check commit 1 retry transaction 1 review 1',
        'scan_labels': '15 pieces, 1 scan rejected',
        'pack_orders': '3 parcels 6 pieces',
        'inspect_carton': 'Review B-48\nUnits before review 7',
        'import_window': '6553f1000000000000000002\n6553f13b0000000000000003\nIn window 2 invalid 1',
        'check_import': 'Rejected row 2 at byte 13\nAccepted rows 1',
        'demand_vector': 'AV-21 shortage days 3',
        'order_balance': 'R-17 remaining 8',
        'checkout_policy': 'Checkout snapshot, majority, commit budget 1500 ms',
        'reprice_order': 'Original 12.50, offer 10.75',
        'receiving': '3 receipts, 20 units',
    },
    'pdf': {
        'compose': 'PDF composition example ok',
        'content_audit': 'Page 1 text operators 1\nPage 2 text operators 1\nPDF page content audit ok',
        'document': 'PDF document ok',
        'document_options': 'PDF encrypted metadata example ok',
        'draw': 'PDF drawing example ok',
        'embed_font': 'PDF embedded font example ok',
        'image': 'PDF image example ok',
        'inspect': 'PDF page inspection ok',
        'invoice': 'PDF formatted invoice example ok',
        'merge': 'PDF page merge example ok',
        'stamp_coverage': 'Stamp opaque 7 translucent 8',
        'gray_strip': 'Gray levels 0 64 128 191 255',
        'negative': '10 film samples inverted',
        'load_band': 'Peak load intervals 3 of 16',
        'parcel_seals': 'Order 0042, two labels, 26 painted cells each',
        'check_marks': 'N12 checked twice with 18 white pixels per mark',
        'seat_changes': 'Seats booked 3 released 1',
        'bin_capacity': '6 bins 8 free positions',
        'stock_heatmap': 'Stock empty 4 low 6 ready 22',
        'scan_rows': 'Row 1 dark 2\nRow 2 dark 0\nRow 3 dark 3\nRows 3 dark pixels 5',
        'stream_output': 'PDF output callback example ok',
    },
    'postgresql': {
        'scanner_labels': 'Labels accepted 1 review 1 missing 1',
        'result_construction': 'PostgreSQL result construction example ok',
        'thread_lock': 'PostgreSQL cooperative thread lock example ok',
    },
    'rabbitmq': {
        'decode_publish': 'RabbitMQ publish record example ok',
        'parcel_headers': 'N12 cold\nB07 regular\n2 parcels',
        'header_batch': 'images retry at byte 27\njobs retry at byte 56\n2 retries',
        'read_frames': 'RabbitMQ message assembled',
        'tls_preflight': 'TLS policy ready for 2 services',
    },
    'rocksdb': {
        'basic': 'rocksdb persistence ok',
        'batches': 'RocksDB write batch example ok',
        'cache': 'RocksDB shared cache example ok',
        'warehouse_scan': 'Pending in west 2',
        'dispatch_book': 'Order 71 paid for Suzhou',
        'parcel_route': 'Parcel 17 received > sorted > shipped',
        'closing_stock': 'Closing stock 24, current stock 21',
        'stop_indexer': 'Resume after shelf A-17',
        'retire_labels': 'Removed 2 expired labels from 2 inventories',
        'prune_catalog': 'Catalog 2 active, 1 expired, 1 price updated',
        'archive_routes': 'Archived route R-17 at dock C',
        'compact_tracking': 'Parcel A:17 shipped, B:26 removed, C:09 south',
        'audit_compaction': 'Routes A:17 dock-5 and B:26 dock-2 verified',
        'short_codes': 'Pick order Z A2 C7 A12, first two-byte shelf A2',
        'compact_stock': 'Stock 17 and 12 verified after child compaction',
        'recover_stock': 'Stock checkpoint restored 18, original 81',
        'compaction_plan': 'Local compaction retained stock 18',
        'flush_health': 'Dispatch A17 flushed, 0 errors reset',
        'dispatch_changes': '3 updates for 2 orders',
        'retire_bins': 'Retired 2 bins, B03 stays active',
        'archive_picks': 'Archived B17 with 24 picks',
        'stock_events': 'Stock 18, flushes 3, compaction observed',
        'import_log': 'Imported 100 orders, retained error messages 0',
        'label_buffer': 'Labels 3 bytes 11 missing 1\nBuffer capacity 8',
        'check_buffers': 'default 4194304\nindex 2097152\nOne buffer per family 6291456',
        'column_families': 'RocksDB column families example ok',
        'indexed': 'RocksDB indexed write example ok',
        'ingest': 'RocksDB external SST example ok',
        'route_cleanup': 'N12 moved east, B07 kept south',
        'label_archive': 'L0 labels: 1 archived, 1 void removed, 2 unchanged',
        'gate_refresh': 'N12 ready at gate 06',
        'dispatch_seal': 'Seal N12, 12 kg loaded',
        'dock_locks': 'A17 held by truck-1, truck-2 booked B03, 0 locks left',
        'inbound_labels': 'IN-31 received 12 pieces at C7',
        'parcel_record': 'P-17 loaded on B03, 1250 grams',
        'shift_inventory': 'A17 opened with 18 units, handed over 23',
        'choose_dock': 'A17 truck-1, B03 truck-2',
        'read_cost': 'Snapshot 2\nRecords 330 bytes\nLabels 80 bytes',
        'read_replica': 'RocksDB secondary report ok',
        'recovery': 'RocksDB recovery example ok',
        'scan': 'RocksDB bounded scan example ok',
        'transactions': 'RocksDB transaction example ok',
        'tuning': 'RocksDB configuration and statistics example ok',
        'wal_replay': 'RocksDB WAL replay ok',
    },
    'yaml': {
        'callbacks': 'YAML callbacks ok',
        'document': 'YAML document ok',
        'lengths': '6 scalars, longest 9 bytes',
        'check_headers': 'Connection changed to close',
        'first_scan': 'Accepted A17 12 and B21 7, skipped 1',
        'stock_export': 'Bin 007 adjustment -3, recount pending',
        'shift_routes': 'Morning trips 9 west next shift 4',
        'packing_note': 'A17 2 packages 9 units',
        'route_limits': 'Line 2 column 13 capacity must be positive',
        'packing_rules': 'carton:\n  limit:\n    # 每件要单独包裹\n    # 不可叠放第二层\n    6 # 件\n  liner:\n    # 易碎品用泡棉内衬\n    foam\nstation: P3\n\npack 14 units in 3 cartons with foam',
        'picking_steps': 'bins:\n- A-03 # 先取纸箱\n# 冷藏区\n- C-07 # 装入保温袋\n- D-12 # 易碎品放在最上层\nstation: P2\n\npicking route P2 last bin D-12',
        'shift_gap': 'sorting shift 3 gap 15 minutes',
        'route_exceptions': 'hospital 08:30 call desk',
        'route_notes': 'North 15 min, South 5 min',
        'printer_labels': 'N12-00042 00042/N12',
        'shelf_tags': 'N12-007 00000421 82.5%',
        'load_templates': '3 cartons 29 units',
        'manifest_slices': 'Active cartons 12',
        'sort_lots': 'Lane A lot 2048\nLane A lot 2050\nManual review 1',
        'dock_manifest': 'Dock 3 unload 72 boxes',
        'slot_manifest': 'Dock A offset 64 Dock B offset 128',
        'label_batches': 'Printed B03, active batches 2',
        'batch_budget': '2 labels retained, 6 live bytes, staging released',
        'seal_routes': '3 labels sealed, sample B02',
        'sort_parcels': '3 parcels dispatched, 1 held for pickup',
        'pallet_weights': '2 pallets, 100 kg, 3 to review',
        'arrival_index': 'Two trucks, 4 labels, 1 repeat',
        'batch_reset': '2 drafts discarded, B03 and A18 ready',
        'reprint_queue': '1 pending label for B03',
        'pickup_cutoff': '# Last pickup for north route\ncutoff: "17:30" # arrive 15 min early\nroute: north',
        'cold_chain': 'N12 peak 5.13 C, hold for review',
        'dispatch_route': 'Dispatch N12 via gate 6',
        'shift_capacity': 'B03 acknowledged, back to 1 lane',
        'manifest_progress': '4 checked, 1 rejected, 24 units',
        'review_picks': 'B03: 2',
        'manifest_pipe': '{"dock": "A17", "units": 24}\n{"dock": "B03", "units": 8}',
        'incoming_files': '24 accepted, review return.json',
        'keep_latest': 'Kept B21 B02, A17 B03',
        'config_changes': 'north 2\nwest 3',
        'anchor_impact': 'Retry policy affects /build, /test',
        'check_quantity': '2,11 Quantity must be positive',
        'shipment_manifest': 'B17 East West 10',
        'dispatch_record': '东区 6 LOAD 09:30',
        'intake_formats': '30 units, review terminal.json',
        'inspect_manifests': '19 pieces, review west',
        'split_load': '2 shipments East West',
        'dispatch_tags': 'A-17 to East',
        'pick_list': 'East 3 lines',
        'route_schema': 'Stock R-02\nReturn T-17',
        'dispatch_plan': 'Dispatch D-17 via west',
        'route_files': 'north 2\nwest 3\nRoutes 2 stops 5',
        'inspect_shipments': 'Rejected shipment forms 1',
        'route_preview': 'east ships milk and bread',
        'scan_batch': '3 scans accepted, 2 repeats',
        'pick_batch': '2 pick tickets packed',
        'record_log': 'Order 71 sent to 苏州',
        'ticket_buffer': 'Ticket fits in 64 bytes',
        'deploy_check': '<  3:10>: [ERR]: Disable debug for production',
        'manifest_audit': '!ci!steps lines 3 through 7',
        'dispatch_zone': 'East cold orders use dock 3',
        'migrate_config': '/http/listenPort 8080',
        'route_owners': '/routes/0 platform\n/routes/2 billing',
        'share_retry': 'api 3 attempts\nworker 3 attempts',
        'deploy_override': '/deploy/targets/1 east\nReady 2026.12 # stable',
        'job_manifest': '"name": "nightly: west"\n"args":\n- "--label"\n- "[blue, green]"\n"env":\n  "DRY_RUN": "false"\n  "BATCH": "0042"',
        'lint_port': 'service.yml:2:7: error: Expected port 1 to 65535\nport: 70000\n      ^~~~~',
        'manifests': 'api app:2\napi metrics:1\nworker jobs:3\n2 services, 3 images',
        'overlay': 'localhost:8080 [http, metrics]',
        'query': 'YAML query ok',
        'region': 'west api\nwest cache\nwest mail',
        'replicas': 'Document 1 /services/1/replicas has 1\nDocument 2 /services/0/replicas has 0\n2 services below the minimum',
        'select_manifest': 'api app:2\nworker jobs:3',
        'sort': 'primary,backup,archive',
        'validate_stock': 'YAML stock validation ok',
        'worker_config': '# 并发任务数\nworkers: 3 # 1 to 8\n# 失败后重试\nretry:\n  delay: 5 # seconds',
        'workers': '3 workers for 6 jobs',
    },
}


# Keep the names used by each example and copy fixtures for standalone runs.
FONTS = {
    'FONT_FIXTURE': 'resources/font_fixture.ttf',
    'PFR_FIXTURE': 'test/fixtures/spacing.pfr',
    'COLOR_FONT_FIXTURE': 'test/fixtures/color_fixture.ttf',
    'VAR_FONT_FIXTURE': 'test/fixtures/variation_fixture.ttf',
    'MM_FONT_FIXTURE': 'test/fixtures/master_fixture.pfa',
    'SFNT_FONT_FIXTURE': 'test/fixtures/sfnt_fixture.ttf',
    'SVG_FONT_FIXTURE': 'test/fixtures/svg_fixture.ttf',
    'SVG_HOOKS_FIXTURE': 'test/fixtures/svg_hooks_fixture.ttf',
    'METRICS_FIXTURE': 'test/fixtures/metrics_fixture.ttf',
    'ATTACHMENT_FIXTURE': 'test/fixtures/attachment_fixture.afm',
}


def offline_cases(root, selected=None):
    for name, examples in OFFLINE.items():
        for stem, expected in examples.items():
            if selected is not None and f'{name}/{stem}' not in selected:
                continue
            source = root / name / 'examples' / (stem + '.xl')
            # Allow exercising older trees without their newer examples.
            if not source.is_file():
                continue
            # Linux engine startup still needs independent validation without a display.
            if name == 'sciter' and os.name != 'nt':
                continue
            if name == 'rabbitmq' and stem == 'tls_preflight':
                manifest = json.loads((root / name / 'xlang.package.json').read_bytes())
                if 'examples/tls_preflight.xl' not in manifest['coverage']['tests']:
                    continue
            yield name, (stem, expected)


def fixtures(folder, stem):
    if folder.name == 'sciter' and stem in ('packing_strip', 'shelf_lights'):
        yield 'SCITER_ENGINES', folder / 'resources'
    if folder.name == 'yaml' and stem == 'route_files':
        yield 'YAML_ROUTES', folder / 'examples/route_files.yaml'
    if folder.name == 'imgui' and stem == 'zone_sign':
        yield 'IMGUI_COLLECTION', folder / 'test/fixtures/labels.ttc'
    if folder.name == 'imgui' and stem == 'bin_label':
        yield 'IMGUI_PRIMARY', folder / 'test/fixtures/metadata_cid.otf'
    if folder.name == 'imgui' and stem in ('zone_font', 'bin_label', 'aisle_sign'):
        yield 'IMGUI_FONT', folder / 'test/fixtures/metrics_fixture.ttf'
    if folder.name == 'jieba':
        yield 'JIEBA_DICT', folder / 'resources'
        # Each standalone run gets its own directory. A file used by another
        # example in the suite is not automatically present in this one.
        source = (folder / 'examples' / (stem + '.xl')).read_text(encoding='utf-8')
        for name in ('logistics.utf8', 'ticket.idf'):
            if name in source:
                yield None, folder / 'examples' / name
    if folder.name == 'pdf' and stem == 'embed_font':
        yield 'PDF_FONT_FIXTURE', folder / 'resources/OpenSans-Regular.ttf'
    if folder.name == 'freetype':
        source = (folder / 'examples' / (stem + '.xl')).read_text(encoding='utf-8')
        for key, path in FONTS.items():
            if 'XLANG_' + key in source:
                yield key, folder / path


def runtime_inputs(root, selected=None):
    files = set()
    for name, (stem, _) in offline_cases(root, selected):
        folder = root / name
        files.update((folder / 'native').iterdir())
        for _, path in fixtures(folder, stem):
            if path.is_dir():
                files.update(f for f in path.rglob('*') if f.is_file())
            else:
                files.add(path)
    return {path.relative_to(root).as_posix(): sha256(path.read_bytes()).hexdigest() for path in sorted(files)}


def run_offline(cli, root, timeout, selected=None):
    if __package__:
        from .check_native_extlib import check_output, run
    else:
        from check_native_extlib import check_output, run

    # Do not inherit input, output, server or hardware overrides from a developer shell.
    base_env = {k: v for k, v in os.environ.items() if not k.upper().startswith('XLANG_')}
    results = {}
    for name, (stem, expected) in offline_cases(root, selected):
        folder = root / name
        source = folder / 'examples' / (stem + '.xl')
        with tempfile.TemporaryDirectory(prefix='xlang-offline-') as directory:
            work = Path(directory).resolve()
            for lib in (folder / 'native').iterdir():
                shutil.copy2(lib, work)
            jit = dict(base_env, XLANG_PACKAGE_PATH=str(root))
            aot = base_env.copy()
            aot['PATH' if os.name == 'nt' else 'LD_LIBRARY_PATH'] = str(work)
            for key, path in fixtures(folder, stem):
                if key is None:
                    # Preserve the relative location of files opened by the
                    # example alongside an existing resource directory.
                    target = work / path.relative_to(folder)
                    target.parent.mkdir(parents=True, exist_ok=True)
                    shutil.copy2(path, target)
                    continue
                jit['XLANG_' + key] = str(path)
                target = work / path.name
                if path.is_dir():
                    shutil.copytree(path, target)
                else:
                    shutil.copy2(path, target)
                aot['XLANG_' + key] = str(target)
            for mode, env in (('jit', jit), ('aot', aot)):
                if name in ('leveldb', 'rocksdb'):
                    env['XLANG_KV_PATH'] = str(work / (mode + '-db'))
                if name == 'yaml' and stem == 'dispatch_plan':
                    env['XLANG_YAML_OUTPUT'] = str(work / (mode + '.yaml'))
                if name == 'pdf':
                    env['XLANG_PDF_FIXTURE'] = str(work / (mode + '.pdf'))
            exe = work / (stem + ('.exe' if os.name == 'nt' else ''))
            print(f'Checking offline example {name}/{stem}', flush=True)
            jit_dir = work / 'jit'
            jit_dir.mkdir()
            stdin = None
            if name == 'yaml' and stem == 'manifest_pipe':
                stdin = 'dock: A17\nunits: 24\n---\ndock: B03\nunits: 8\n'
            elif name == 'mongodb' and stem == 'scan_dispatches':
                stdin = '{"state":"ready","grams":750}\n{"state":"hold"}\n{"state":"ready","grams":500}\n'
            elif name == 'mongodb' and stem == 'receive_pipe':
                stdin = '{"units":5}\n{"units":0}\n{"units":{"$numberLong":"12"}}\n{"units":"4"}\n'
            actual = check_output([cli, 'run', source], jit, jit_dir, expected, timeout, stdin=stdin)
            run([cli, 'build', source, '-o', exe], jit, cli.parent, timeout)
            check_output([exe], aot, work, expected, timeout, stdin=stdin)
            for env in (jit, aot):
                if name in ('leveldb', 'rocksdb') and not Path(env['XLANG_KV_PATH']).is_dir():
                    raise RuntimeError(f'{source} did not create its temporary database')
                if name == 'pdf' and not Path(env['XLANG_PDF_FIXTURE']).read_bytes().startswith(b'%PDF-'):
                    raise RuntimeError(f'{source} did not create a PDF')
            results[source.relative_to(root).as_posix()] = {'jit': True, 'aot': True, 'stdout': actual}
    return results


def example_name(root, source):
    package, section, *tail = source.relative_to(root).parts
    if section != 'examples':
        raise ValueError(f'Unexpected example path: {source}')
    return package + '/' + Path(*tail).with_suffix('').as_posix()


def inventory(root, selected=None):
    packages, inputs, examples = {}, {}, []
    wanted = PACKAGES if selected is None else {item.partition('/')[0] for item in selected}
    if not wanted or wanted - PACKAGES:
        raise ValueError('Select a known example using --example package/name')
    for package in sorted(wanted):
        folder = root / package
        manifest = folder / 'xlang.package.json'
        if not manifest.is_file():
            raise ValueError(f'Missing package manifest: {manifest}')
        metadata = json.loads(manifest.read_bytes())
        if metadata['name'] != package:
            raise ValueError(f'Unexpected package name in {manifest}')
        members = sorted((folder / 'examples').rglob('*.xl'))
        if not members:
            raise ValueError(f'Missing xlang examples in {folder}')
        if selected is not None:
            members = [p for p in members if example_name(root, p) in selected]
        for path in [manifest, *(folder / name for name in metadata['artifact']['xlSources']), *members]:
            if not path.resolve().is_relative_to(folder.resolve()):
                raise ValueError(f'Unexpected source outside {folder}')
            inputs[path.relative_to(root).as_posix()] = sha256(path.read_bytes()).hexdigest()
        examples.extend(members)
        packages[package] = {'version': metadata['version'], 'examples': len(members)}
    if selected is not None:
        missing = set(selected) - {example_name(root, path) for path in examples}
        if missing:
            raise ValueError(f'Unknown example(s): {", ".join(sorted(missing))}. Use --list to see available names.')
    return packages, inputs, examples


def offline_names(root, selected=None):
    return {f'{name}/{stem}' for name, (stem, _) in offline_cases(root, selected)}


def check(cli, root, jobs, timeout, offline=False, selected=None):
    packages, inputs, examples = inventory(root, selected)
    if selected is not None and offline:
        unavailable = set(selected) - offline_names(root, selected)
        if unavailable:
            raise ValueError(f'Not in offline suite: {", ".join(sorted(unavailable))}. Omit --run-offline for xl check.')
    native = runtime_inputs(root, selected) if offline else {}
    executable = sha256(cli.read_bytes()).hexdigest()
    env = dict(os.environ, XLANG_PACKAGE_PATH=str(root))

    def run(source):
        result = subprocess.run([cli, 'check', source], cwd=cli.parent, env=env, timeout=timeout,
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                encoding='utf-8', errors='replace')
        if result.returncode:
            raise RuntimeError(f'{source}: xl check exited {result.returncode}\n{result.stdout}')
        return source.relative_to(root).as_posix()

    with ThreadPoolExecutor(max_workers=jobs) as pool:
        passed = list(pool.map(run, examples))
    runs = run_offline(cli, root, timeout, selected) if offline else {}
    if offline and native != runtime_inputs(root, selected):
        raise RuntimeError('Offline libraries or resources changed during the checks')
    if (packages, inputs, examples) != inventory(root, selected) or sha256(cli.read_bytes()).hexdigest() != executable:
        raise RuntimeError('CLI, package sources or examples changed during the checks')
    return {'offline': runs, 'offlineInputsSha256': native, 'schema': 1, 'command': 'xl check', 'cliSha256': executable, 'packages': packages,
            'inputsSha256': inputs, 'passed': passed}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cli', type=Path)
    parser.add_argument('--list', action='store_true', help='List available examples and offline eligibility without running xl')
    parser.add_argument('--example', action='append', metavar='PACKAGE/NAME',
                        help='Select an exact example name from --list. Repeat to select more than one.')
    parser.add_argument('--package-root', type=Path, required=True)
    parser.add_argument('--timeout', type=int, default=300)
    parser.add_argument('--jobs', type=int, default=1)
    parser.add_argument('--run-offline', action='store_true',
                        help='Also run supported offline examples through JIT and standalone AOT')
    parser.add_argument('--receipt', type=Path)
    args = parser.parse_args()
    if args.timeout < 1 or args.jobs < 1:
        parser.error('Timeout and job count must be positive')
    root = args.package_root.resolve(strict=True)
    selected = set(args.example) if args.example else None
    try:
        if args.list:
            if args.receipt or args.run_offline:
                parser.error('--list cannot create a receipt or run examples')
            examples = inventory(root, selected)[2]
            offline = offline_names(root, selected)
            for source in examples:
                name = example_name(root, source)
                print(name, 'offline' if name in offline else 'check-only', sep='\t')
            return
        if not args.cli:
            parser.error('--cli is required unless listing examples')
        result = check(args.cli.resolve(strict=True), root, args.jobs, args.timeout, args.run_offline, selected)
    except ValueError as error:
        parser.error(str(error))
    if args.run_offline:
        if selected is not None:
            for relative, run in result['offline'].items():
                print(example_name(root, root / relative))
                print(run['stdout'])
        print(f'JIT and standalone AOT passed for {len(result["offline"])} offline examples')
    if args.receipt:
        with args.receipt.open('x', encoding='utf-8', newline='\n') as output:
            json.dump(result, output, indent=2, sort_keys=True, ensure_ascii=False)
            output.write('\n')
    print(f'xl check passed for {len(result["passed"])} examples from {len(result["packages"])} packages')


if __name__ == '__main__':
    main()
