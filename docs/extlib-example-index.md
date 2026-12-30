# 十五个扩展库的范例索引

[Windows x64 合并目录记录](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261230-202.json)覆盖 529 个范例。其中 333 个在合并目录中离线运行，另有 188 个在各自的包中运行，8 个使用模拟设备。

按包名和范例名查找源码。[运行指南](extlib-examples.md)说明如何准备候选目录与测试环境。Linux 版本和验收范围见[双平台进度](extlib-api-parity.md)。

在[配置好候选目录](extlib-examples.md#先跑离线范例)后，可按下列命令运行单个离线范例。以 `yaml/region` 为例，斜杠前是包名，后面是本页列出的范例名。

```powershell
python tools/check_extlib_examples.py --cli $xl --package-root $packages --example yaml/region --run-offline
```

对其余范例省略 `--run-offline` 即可只做静态检查。实际运行前请确认隔离的服务、图形环境或设备夹具。模拟设备的结果不代表实体硬件已通过验收。LevelDB 和 RocksDB 的 `basic` 由同一份源码模板生成。

[YAML](#yaml) | [LevelDB](#leveldb) | [MongoDB](#mongodb) | [MySQL](#mysql) | [PostgreSQL](#postgresql) | [RabbitMQ](#rabbitmq) | [RocksDB](#rocksdb) | [FreeType](#freetype) | [GLAD](#glad) | [ImGui](#imgui) | [Jieba](#jieba) | [PDFio](#pdfio) | [Sciter](#sciter) | [独立 WebView](#独立-webview) | [libusb](#libusb)

## YAML

版本 2.74.0，共 75 个范例。

**合并目录离线运行（75）**

[anchor_impact](../lib/bindings/yaml/examples/anchor_impact.xl)、[arrival_index](../lib/bindings/yaml/examples/arrival_index.xl)、[batch_budget](../lib/bindings/yaml/examples/batch_budget.xl)、[batch_reset](../lib/bindings/yaml/examples/batch_reset.xl)、[callbacks](../lib/bindings/yaml/examples/callbacks.xl)、[check_headers](../lib/bindings/yaml/examples/check_headers.xl)、[check_quantity](../lib/bindings/yaml/examples/check_quantity.xl)、[cold_chain](../lib/bindings/yaml/examples/cold_chain.xl)、[config_changes](../lib/bindings/yaml/examples/config_changes.xl)、[deploy_check](../lib/bindings/yaml/examples/deploy_check.xl)、[deploy_override](../lib/bindings/yaml/examples/deploy_override.xl)、[dispatch_plan](../lib/bindings/yaml/examples/dispatch_plan.xl)、[dispatch_record](../lib/bindings/yaml/examples/dispatch_record.xl)、[dispatch_route](../lib/bindings/yaml/examples/dispatch_route.xl)、[dispatch_tags](../lib/bindings/yaml/examples/dispatch_tags.xl)、[dispatch_zone](../lib/bindings/yaml/examples/dispatch_zone.xl)、[dock_manifest](../lib/bindings/yaml/examples/dock_manifest.xl)、[document](../lib/bindings/yaml/examples/document.xl)、[first_scan](../lib/bindings/yaml/examples/first_scan.xl)、[incoming_files](../lib/bindings/yaml/examples/incoming_files.xl)、[inspect_manifests](../lib/bindings/yaml/examples/inspect_manifests.xl)、[inspect_shipments](../lib/bindings/yaml/examples/inspect_shipments.xl)、[intake_formats](../lib/bindings/yaml/examples/intake_formats.xl)、[job_manifest](../lib/bindings/yaml/examples/job_manifest.xl)、[keep_latest](../lib/bindings/yaml/examples/keep_latest.xl)、[label_batches](../lib/bindings/yaml/examples/label_batches.xl)、[lengths](../lib/bindings/yaml/examples/lengths.xl)、[lint_port](../lib/bindings/yaml/examples/lint_port.xl)、[load_templates](../lib/bindings/yaml/examples/load_templates.xl)、[manifest_audit](../lib/bindings/yaml/examples/manifest_audit.xl)、[manifest_pipe](../lib/bindings/yaml/examples/manifest_pipe.xl)、[manifest_progress](../lib/bindings/yaml/examples/manifest_progress.xl)、[manifest_slices](../lib/bindings/yaml/examples/manifest_slices.xl)、[manifests](../lib/bindings/yaml/examples/manifests.xl)、[migrate_config](../lib/bindings/yaml/examples/migrate_config.xl)、[overlay](../lib/bindings/yaml/examples/overlay.xl)、[packing_note](../lib/bindings/yaml/examples/packing_note.xl)、[pallet_weights](../lib/bindings/yaml/examples/pallet_weights.xl)、[pick_batch](../lib/bindings/yaml/examples/pick_batch.xl)、[pick_list](../lib/bindings/yaml/examples/pick_list.xl)、[picking_steps](../lib/bindings/yaml/examples/picking_steps.xl)、[pickup_cutoff](../lib/bindings/yaml/examples/pickup_cutoff.xl)、[printer_labels](../lib/bindings/yaml/examples/printer_labels.xl)、[query](../lib/bindings/yaml/examples/query.xl)、[record_log](../lib/bindings/yaml/examples/record_log.xl)、[region](../lib/bindings/yaml/examples/region.xl)、[replicas](../lib/bindings/yaml/examples/replicas.xl)、[reprint_queue](../lib/bindings/yaml/examples/reprint_queue.xl)、[review_picks](../lib/bindings/yaml/examples/review_picks.xl)、[route_exceptions](../lib/bindings/yaml/examples/route_exceptions.xl)、[route_files](../lib/bindings/yaml/examples/route_files.xl)、[route_limits](../lib/bindings/yaml/examples/route_limits.xl)、[route_notes](../lib/bindings/yaml/examples/route_notes.xl)、[route_owners](../lib/bindings/yaml/examples/route_owners.xl)、[route_preview](../lib/bindings/yaml/examples/route_preview.xl)、[route_schema](../lib/bindings/yaml/examples/route_schema.xl)、[scan_batch](../lib/bindings/yaml/examples/scan_batch.xl)、[seal_routes](../lib/bindings/yaml/examples/seal_routes.xl)、[select_manifest](../lib/bindings/yaml/examples/select_manifest.xl)、[share_retry](../lib/bindings/yaml/examples/share_retry.xl)、[shelf_tags](../lib/bindings/yaml/examples/shelf_tags.xl)、[shift_capacity](../lib/bindings/yaml/examples/shift_capacity.xl)、[shift_gap](../lib/bindings/yaml/examples/shift_gap.xl)、[shift_routes](../lib/bindings/yaml/examples/shift_routes.xl)、[shipment_manifest](../lib/bindings/yaml/examples/shipment_manifest.xl)、[slot_manifest](../lib/bindings/yaml/examples/slot_manifest.xl)、[sort](../lib/bindings/yaml/examples/sort.xl)、[sort_lots](../lib/bindings/yaml/examples/sort_lots.xl)、[sort_parcels](../lib/bindings/yaml/examples/sort_parcels.xl)、[split_load](../lib/bindings/yaml/examples/split_load.xl)、[stock_export](../lib/bindings/yaml/examples/stock_export.xl)、[ticket_buffer](../lib/bindings/yaml/examples/ticket_buffer.xl)、[validate_stock](../lib/bindings/yaml/examples/validate_stock.xl)、[worker_config](../lib/bindings/yaml/examples/worker_config.xl)、[workers](../lib/bindings/yaml/examples/workers.xl)

## LevelDB

版本 2.32.0，共 32 个范例。

**合并目录离线运行（32）**

[background](../lib/bindings/kv_native/examples/background.xl)、[basic](../lib/bindings/kv_native/examples/basic.xl.in)、[batch_budget](../lib/bindings/kv_native/examples/batch_budget.xl)、[bin_audit](../lib/bindings/kv_native/examples/bin_audit.xl)、[bin_lookup](../lib/bindings/kv_native/examples/bin_lookup.xl)、[catalog_filter](../lib/bindings/kv_native/examples/catalog_filter.xl)、[dependencies](../lib/bindings/kv_native/examples/dependencies.xl)、[dispatch_trace](../lib/bindings/kv_native/examples/dispatch_trace.xl)、[environment](../lib/bindings/kv_native/examples/environment.xl)、[index_route](../lib/bindings/kv_native/examples/index_route.xl)、[inventory_audit](../lib/bindings/kv_native/examples/inventory_audit.xl)、[inventory_note](../lib/bindings/kv_native/examples/inventory_note.xl)、[iterators](../lib/bindings/kv_native/examples/iterators.xl)、[join_labels](../lib/bindings/kv_native/examples/join_labels.xl)、[maintenance](../lib/bindings/kv_native/examples/maintenance.xl)、[optional_note](../lib/bindings/kv_native/examples/optional_note.xl)、[preview](../lib/bindings/kv_native/examples/preview.xl)、[price_table](../lib/bindings/kv_native/examples/price_table.xl)、[receiving_log](../lib/bindings/kv_native/examples/receiving_log.xl)、[recover_records](../lib/bindings/kv_native/examples/recover_records.xl)、[response_cache](../lib/bindings/kv_native/examples/response_cache.xl)、[restock_table](../lib/bindings/kv_native/examples/restock_table.xl)、[scan_manifest](../lib/bindings/kv_native/examples/scan_manifest.xl)、[shelf_index](../lib/bindings/kv_native/examples/shelf_index.xl)、[shipment_journal](../lib/bindings/kv_native/examples/shipment_journal.xl)、[snapshot](../lib/bindings/kv_native/examples/snapshot.xl)、[start_catalog](../lib/bindings/kv_native/examples/start_catalog.xl)、[stock_handoff](../lib/bindings/kv_native/examples/stock_handoff.xl)、[stock_review](../lib/bindings/kv_native/examples/stock_review.xl)、[table](../lib/bindings/kv_native/examples/table.xl)、[tenant_keys](../lib/bindings/kv_native/examples/tenant_keys.xl)、[warehouse_cache](../lib/bindings/kv_native/examples/warehouse_cache.xl)

## MongoDB

版本 2.75.0，共 77 个范例。

**合并目录离线运行（51）**

[api_profile](../lib/bindings/mongodb/examples/api_profile.xl)、[batch_relay](../lib/bindings/mongodb/examples/batch_relay.xl)、[bson](../lib/bindings/mongodb/examples/bson.xl)、[bson_batches](../lib/bindings/mongodb/examples/bson_batches.xl)、[check_import](../lib/bindings/mongodb/examples/check_import.xl)、[checkout_policy](../lib/bindings/mongodb/examples/checkout_policy.xl)、[close_manifest](../lib/bindings/mongodb/examples/close_manifest.xl)、[count_receipts](../lib/bindings/mongodb/examples/count_receipts.xl)、[demand_vector](../lib/bindings/mongodb/examples/demand_vector.xl)、[dispatch_gate](../lib/bindings/mongodb/examples/dispatch_gate.xl)、[dispatch_label](../lib/bindings/mongodb/examples/dispatch_label.xl)、[dispatch_packet](../lib/bindings/mongodb/examples/dispatch_packet.xl)、[handoff_delay](../lib/bindings/mongodb/examples/handoff_delay.xl)、[handover](../lib/bindings/mongodb/examples/handover.xl)、[import_fallback](../lib/bindings/mongodb/examples/import_fallback.xl)、[import_window](../lib/bindings/mongodb/examples/import_window.xl)、[inspect_carton](../lib/bindings/mongodb/examples/inspect_carton.xl)、[inspection_fields](../lib/bindings/mongodb/examples/inspection_fields.xl)、[label_scan](../lib/bindings/mongodb/examples/label_scan.xl)、[last_manifest](../lib/bindings/mongodb/examples/last_manifest.xl)、[merge_scans](../lib/bindings/mongodb/examples/merge_scans.xl)、[order_balance](../lib/bindings/mongodb/examples/order_balance.xl)、[pack_orders](../lib/bindings/mongodb/examples/pack_orders.xl)、[packing_slip](../lib/bindings/mongodb/examples/packing_slip.xl)、[parcel_buffer](../lib/bindings/mongodb/examples/parcel_buffer.xl)、[pick_list](../lib/bindings/mongodb/examples/pick_list.xl)、[pick_routes](../lib/bindings/mongodb/examples/pick_routes.xl)、[receive_pipe](../lib/bindings/mongodb/examples/receive_pipe.xl)、[receiving](../lib/bindings/mongodb/examples/receiving.xl)、[reconcile_scans](../lib/bindings/mongodb/examples/reconcile_scans.xl)、[reprice_order](../lib/bindings/mongodb/examples/reprice_order.xl)、[resume_import](../lib/bindings/mongodb/examples/resume_import.xl)、[resume_labels](../lib/bindings/mongodb/examples/resume_labels.xl)、[retry_budget](../lib/bindings/mongodb/examples/retry_budget.xl)、[retry_review](../lib/bindings/mongodb/examples/retry_review.xl)、[scale_alerts](../lib/bindings/mongodb/examples/scale_alerts.xl)、[scale_slots](../lib/bindings/mongodb/examples/scale_slots.xl)、[scan_batch](../lib/bindings/mongodb/examples/scan_batch.xl)、[scan_counter](../lib/bindings/mongodb/examples/scan_counter.xl)、[scan_dispatches](../lib/bindings/mongodb/examples/scan_dispatches.xl)、[scan_labels](../lib/bindings/mongodb/examples/scan_labels.xl)、[scan_lot](../lib/bindings/mongodb/examples/scan_lot.xl)、[scan_relay](../lib/bindings/mongodb/examples/scan_relay.xl)、[secure_dispatch](../lib/bindings/mongodb/examples/secure_dispatch.xl)、[sensor_packet](../lib/bindings/mongodb/examples/sensor_packet.xl)、[shelf_code](../lib/bindings/mongodb/examples/shelf_code.xl)、[shelf_preview](../lib/bindings/mongodb/examples/shelf_preview.xl)、[shift_handoff](../lib/bindings/mongodb/examples/shift_handoff.xl)、[shipment_channel](../lib/bindings/mongodb/examples/shipment_channel.xl)、[warehouse_uri](../lib/bindings/mongodb/examples/warehouse_uri.xl)、[worker_snapshot](../lib/bindings/mongodb/examples/worker_snapshot.xl)

**逐包运行（26）**

[aggregate](../lib/bindings/mongodb/examples/aggregate.xl)、[bulk_inventory](../lib/bindings/mongodb/examples/bulk_inventory.xl)、[catalog_budget](../lib/bindings/mongodb/examples/catalog_budget.xl)、[claim_job](../lib/bindings/mongodb/examples/claim_job.xl)、[command_latency](../lib/bindings/mongodb/examples/command_latency.xl)、[command_logs](../lib/bindings/mongodb/examples/command_logs.xl)、[database_inventory](../lib/bindings/mongodb/examples/database_inventory.xl)、[dispatch_archive](../lib/bindings/mongodb/examples/dispatch_archive.xl)、[dispatch_probe](../lib/bindings/mongodb/examples/dispatch_probe.xl)、[dispatch_ready](../lib/bindings/mongodb/examples/dispatch_ready.xl)、[packing_lane](../lib/bindings/mongodb/examples/packing_lane.xl)、[query](../lib/bindings/mongodb/examples/query.xl)、[reconcile_stock](../lib/bindings/mongodb/examples/reconcile_stock.xl)、[replica_report](../lib/bindings/mongodb/examples/replica_report.xl)、[reprint_ticket](../lib/bindings/mongodb/examples/reprint_ticket.xl)、[restock](../lib/bindings/mongodb/examples/restock.xl)、[retire_labels](../lib/bindings/mongodb/examples/retire_labels.xl)、[role_audit](../lib/bindings/mongodb/examples/role_audit.xl)、[scanner_health](../lib/bindings/mongodb/examples/scanner_health.xl)、[scanner_startup](../lib/bindings/mongodb/examples/scanner_startup.xl)、[server_probe](../lib/bindings/mongodb/examples/server_probe.xl)、[shipment_page](../lib/bindings/mongodb/examples/shipment_page.xl)、[shipping_labels](../lib/bindings/mongodb/examples/shipping_labels.xl)、[stable_health](../lib/bindings/mongodb/examples/stable_health.xl)、[stock_audit](../lib/bindings/mongodb/examples/stock_audit.xl)、[stock_feed](../lib/bindings/mongodb/examples/stock_feed.xl)

## MySQL

版本 2.40.0，共 42 个范例。

**合并目录离线运行（9）**

[archive_commits](../lib/bindings/mysql/examples/archive_commits.xl)、[audit_orders](../lib/bindings/mysql/examples/audit_orders.xl)、[batch_tags](../lib/bindings/mysql/examples/batch_tags.xl)、[driver_profile](../lib/bindings/mysql/examples/driver_profile.xl)、[label_payload](../lib/bindings/mysql/examples/label_payload.xl)、[label_workers](../lib/bindings/mysql/examples/label_workers.xl)、[parcel_labels](../lib/bindings/mysql/examples/parcel_labels.xl)、[pick_ticket](../lib/bindings/mysql/examples/pick_ticket.xl)、[resume_orders](../lib/bindings/mysql/examples/resume_orders.xl)

**逐包运行（33）**

[async_arrivals](../lib/bindings/mysql/examples/async_arrivals.xl)、[async_pick](../lib/bindings/mysql/examples/async_pick.xl)、[async_reports](../lib/bindings/mysql/examples/async_reports.xl)、[async_restock](../lib/bindings/mysql/examples/async_restock.xl)、[async_warehouse](../lib/bindings/mysql/examples/async_warehouse.xl)、[bulk_stock](../lib/bindings/mysql/examples/bulk_stock.xl)、[carton_plan](../lib/bindings/mysql/examples/carton_plan.xl)、[check_import](../lib/bindings/mysql/examples/check_import.xl)、[compare_offers](../lib/bindings/mysql/examples/compare_offers.xl)、[counter_handoff](../lib/bindings/mysql/examples/counter_handoff.xl)、[crate_feed](../lib/bindings/mysql/examples/crate_feed.xl)、[delivery_columns](../lib/bindings/mysql/examples/delivery_columns.xl)、[dispatch_session](../lib/bindings/mysql/examples/dispatch_session.xl)、[dock_health](../lib/bindings/mysql/examples/dock_health.xl)、[freight_quote](../lib/bindings/mysql/examples/freight_quote.xl)、[inbound_csv](../lib/bindings/mysql/examples/inbound_csv.xl)、[intake_gate](../lib/bindings/mysql/examples/intake_gate.xl)、[prepared_query](../lib/bindings/mysql/examples/prepared_query.xl)、[print_label](../lib/bindings/mysql/examples/print_label.xl)、[query](../lib/bindings/mysql/examples/query.xl)、[query_budget](../lib/bindings/mysql/examples/query_budget.xl)、[read_pages](../lib/bindings/mysql/examples/read_pages.xl)、[restock_card](../lib/bindings/mysql/examples/restock_card.xl)、[sensor_rows](../lib/bindings/mysql/examples/sensor_rows.xl)、[service_report](../lib/bindings/mysql/examples/service_report.xl)、[session_visibility](../lib/bindings/mysql/examples/session_visibility.xl)、[shift_change](../lib/bindings/mysql/examples/shift_change.xl)、[shipment_changes](../lib/bindings/mysql/examples/shipment_changes.xl)、[shipment_pages](../lib/bindings/mysql/examples/shipment_pages.xl)、[stock_preview](../lib/bindings/mysql/examples/stock_preview.xl)、[stream_report](../lib/bindings/mysql/examples/stream_report.xl)、[warehouse_totals](../lib/bindings/mysql/examples/warehouse_totals.xl)、[watch_commits](../lib/bindings/mysql/examples/watch_commits.xl)

## PostgreSQL

版本 2.20.0，共 21 个范例。

**合并目录离线运行（3）**

[result_construction](../lib/bindings/postgresql/examples/result_construction.xl)、[scanner_labels](../lib/bindings/postgresql/examples/scanner_labels.xl)、[thread_lock](../lib/bindings/postgresql/examples/thread_lock.xl)

**逐包运行（18）**

[bin_totals](../lib/bindings/postgresql/examples/bin_totals.xl)、[credentials](../lib/bindings/postgresql/examples/credentials.xl)、[dispatch_notice](../lib/bindings/postgresql/examples/dispatch_notice.xl)、[fast_path](../lib/bindings/postgresql/examples/fast_path.xl)、[label_attachment](../lib/bindings/postgresql/examples/label_attachment.xl)、[large_object](../lib/bindings/postgresql/examples/large_object.xl)、[legacy_copy](../lib/bindings/postgresql/examples/legacy_copy.xl)、[notices](../lib/bindings/postgresql/examples/notices.xl)、[oauth](../lib/bindings/postgresql/examples/oauth.xl)、[order_batch](../lib/bindings/postgresql/examples/order_batch.xl)、[output_trace](../lib/bindings/postgresql/examples/output_trace.xl)、[prepared_copy](../lib/bindings/postgresql/examples/prepared_copy.xl)、[probe](../lib/bindings/postgresql/examples/probe.xl)、[query](../lib/bindings/postgresql/examples/query.xl)、[receipts_csv](../lib/bindings/postgresql/examples/receipts_csv.xl)、[replenishment](../lib/bindings/postgresql/examples/replenishment.xl)、[stock_deadline](../lib/bindings/postgresql/examples/stock_deadline.xl)、[transactions](../lib/bindings/postgresql/examples/transactions.xl)

## RabbitMQ

版本 2.20.1，共 21 个范例。

**合并目录离线运行（5）**

[decode_publish](../lib/bindings/rabbitmq/examples/decode_publish.xl)、[header_batch](../lib/bindings/rabbitmq/examples/header_batch.xl)、[parcel_headers](../lib/bindings/rabbitmq/examples/parcel_headers.xl)、[read_frames](../lib/bindings/rabbitmq/examples/read_frames.xl)、[tls_preflight](../lib/bindings/rabbitmq/examples/tls_preflight.xl)

**逐包运行（16）**

[arguments](../lib/bindings/rabbitmq/examples/arguments.xl)、[channels](../lib/bindings/rabbitmq/examples/channels.xl)、[check_broker](../lib/bindings/rabbitmq/examples/check_broker.xl)、[consume](../lib/bindings/rabbitmq/examples/consume.xl)、[dispatch_batch](../lib/bindings/rabbitmq/examples/dispatch_batch.xl)、[message](../lib/bindings/rabbitmq/examples/message.xl)、[pause_orders](../lib/bindings/rabbitmq/examples/pause_orders.xl)、[properties](../lib/bindings/rabbitmq/examples/properties.xl)、[protocol_inbox](../lib/bindings/rabbitmq/examples/protocol_inbox.xl)、[publisher](../lib/bindings/rabbitmq/examples/publisher.xl)、[queue_health](../lib/bindings/rabbitmq/examples/queue_health.xl)、[renew_worker](../lib/bindings/rabbitmq/examples/renew_worker.xl)、[returns](../lib/bindings/rabbitmq/examples/returns.xl)、[routing](../lib/bindings/rabbitmq/examples/routing.xl)、[tls](../lib/bindings/rabbitmq/examples/tls.xl)、[uri](../lib/bindings/rabbitmq/examples/uri.xl)

## RocksDB

版本 2.43.0，共 43 个范例。

**合并目录离线运行（43）**

[archive_picks](../lib/bindings/kv_native/examples/archive_picks.xl)、[archive_routes](../lib/bindings/kv_native/examples/archive_routes.xl)、[audit_compaction](../lib/bindings/kv_native/examples/audit_compaction.xl)、[basic](../lib/bindings/kv_native/examples/basic.xl.in)、[batches](../lib/bindings/kv_native/examples/batches.xl)、[cache](../lib/bindings/kv_native/examples/cache.xl)、[check_buffers](../lib/bindings/kv_native/examples/check_buffers.xl)、[choose_dock](../lib/bindings/kv_native/examples/choose_dock.xl)、[closing_stock](../lib/bindings/kv_native/examples/closing_stock.xl)、[column_families](../lib/bindings/kv_native/examples/column_families.xl)、[compact_stock](../lib/bindings/kv_native/examples/compact_stock.xl)、[compact_tracking](../lib/bindings/kv_native/examples/compact_tracking.xl)、[compaction_plan](../lib/bindings/kv_native/examples/compaction_plan.xl)、[dispatch_book](../lib/bindings/kv_native/examples/dispatch_book.xl)、[dispatch_changes](../lib/bindings/kv_native/examples/dispatch_changes.xl)、[dispatch_seal](../lib/bindings/kv_native/examples/dispatch_seal.xl)、[dock_locks](../lib/bindings/kv_native/examples/dock_locks.xl)、[flush_health](../lib/bindings/kv_native/examples/flush_health.xl)、[gate_refresh](../lib/bindings/kv_native/examples/gate_refresh.xl)、[import_log](../lib/bindings/kv_native/examples/import_log.xl)、[indexed](../lib/bindings/kv_native/examples/indexed.xl)、[ingest](../lib/bindings/kv_native/examples/ingest.xl)、[label_archive](../lib/bindings/kv_native/examples/label_archive.xl)、[label_buffer](../lib/bindings/kv_native/examples/label_buffer.xl)、[parcel_record](../lib/bindings/kv_native/examples/parcel_record.xl)、[parcel_route](../lib/bindings/kv_native/examples/parcel_route.xl)、[prune_catalog](../lib/bindings/kv_native/examples/prune_catalog.xl)、[read_cost](../lib/bindings/kv_native/examples/read_cost.xl)、[read_replica](../lib/bindings/kv_native/examples/read_replica.xl)、[recover_stock](../lib/bindings/kv_native/examples/recover_stock.xl)、[recovery](../lib/bindings/kv_native/examples/recovery.xl)、[retire_bins](../lib/bindings/kv_native/examples/retire_bins.xl)、[retire_labels](../lib/bindings/kv_native/examples/retire_labels.xl)、[route_cleanup](../lib/bindings/kv_native/examples/route_cleanup.xl)、[scan](../lib/bindings/kv_native/examples/scan.xl)、[shift_inventory](../lib/bindings/kv_native/examples/shift_inventory.xl)、[short_codes](../lib/bindings/kv_native/examples/short_codes.xl)、[stock_events](../lib/bindings/kv_native/examples/stock_events.xl)、[stop_indexer](../lib/bindings/kv_native/examples/stop_indexer.xl)、[transactions](../lib/bindings/kv_native/examples/transactions.xl)、[tuning](../lib/bindings/kv_native/examples/tuning.xl)、[wal_replay](../lib/bindings/kv_native/examples/wal_replay.xl)、[warehouse_scan](../lib/bindings/kv_native/examples/warehouse_scan.xl)

## FreeType

版本 2.28.0，共 30 个范例。

**合并目录离线运行（30）**

[atlas_stroke](../lib/bindings/freetype/examples/atlas_stroke.xl)、[attachment](../lib/bindings/freetype/examples/attachment.xl)、[backup_font](../lib/bindings/freetype/examples/backup_font.xl)、[bitmap](../lib/bindings/freetype/examples/bitmap.xl)、[cache](../lib/bindings/freetype/examples/cache.xl)、[color](../lib/bindings/freetype/examples/color.xl)、[computations](../lib/bindings/freetype/examples/computations.xl)、[face](../lib/bindings/freetype/examples/face.xl)、[font_budget](../lib/bindings/freetype/examples/font_budget.xl)、[font_menu](../lib/bindings/freetype/examples/font_menu.xl)、[font_slice](../lib/bindings/freetype/examples/font_slice.xl)、[glyph](../lib/bindings/freetype/examples/glyph.xl)、[glyph_image](../lib/bindings/freetype/examples/glyph_image.xl)、[glyph_source](../lib/bindings/freetype/examples/glyph_source.xl)、[label_spacing](../lib/bindings/freetype/examples/label_spacing.xl)、[label_weight](../lib/bindings/freetype/examples/label_weight.xl)、[lcd](../lib/bindings/freetype/examples/lcd.xl)、[metadata](../lib/bindings/freetype/examples/metadata.xl)、[metrics](../lib/bindings/freetype/examples/metrics.xl)、[outline](../lib/bindings/freetype/examples/outline.xl)、[price_label](../lib/bindings/freetype/examples/price_label.xl)、[raster](../lib/bindings/freetype/examples/raster.xl)、[receipt_width](../lib/bindings/freetype/examples/receipt_width.xl)、[sfnt](../lib/bindings/freetype/examples/sfnt.xl)、[sizes](../lib/bindings/freetype/examples/sizes.xl)、[stroker](../lib/bindings/freetype/examples/stroker.xl)、[svg](../lib/bindings/freetype/examples/svg.xl)、[svg_hooks](../lib/bindings/freetype/examples/svg_hooks.xl)、[synthesis](../lib/bindings/freetype/examples/synthesis.xl)、[variation](../lib/bindings/freetype/examples/variation.xl)

## GLAD

版本 2.19.0，共 22 个范例。

**合并目录离线运行（1）**

[renderer_plan](../lib/bindings/glad/examples/renderer_plan.xl)

**逐包运行（21）**

[aisle_preview](../lib/bindings/glad/examples/aisle_preview.xl)、[atlas_preview](../lib/bindings/glad/examples/atlas_preview.xl)、[compute](../lib/bindings/glad/examples/compute.xl)、[context](../lib/bindings/glad/examples/context.xl)、[debug_events](../lib/bindings/glad/examples/debug_events.xl)、[debug_log](../lib/bindings/glad/examples/debug_log.xl)、[dock_lights](../lib/bindings/glad/examples/dock_lights.xl)、[driver_features](../lib/bindings/glad/examples/driver_features.xl)、[frame_budget](../lib/bindings/glad/examples/frame_budget.xl)、[inspect_slot](../lib/bindings/glad/examples/inspect_slot.xl)、[label_preview](../lib/bindings/glad/examples/label_preview.xl)、[lane_buffer](../lib/bindings/glad/examples/lane_buffer.xl)、[material_check](../lib/bindings/glad/examples/material_check.xl)、[pick_grid](../lib/bindings/glad/examples/pick_grid.xl)、[program_reload](../lib/bindings/glad/examples/program_reload.xl)、[rack_signal](../lib/bindings/glad/examples/rack_signal.xl)、[shelf_map](../lib/bindings/glad/examples/shelf_map.xl)、[status_palette](../lib/bindings/glad/examples/status_palette.xl)、[texture_budget](../lib/bindings/glad/examples/texture_budget.xl)、[texture_quality](../lib/bindings/glad/examples/texture_quality.xl)、[triangle](../lib/bindings/glad/examples/triangle.xl)

## ImGui

版本 2.43.0，共 48 个范例。

**合并目录离线运行（38）**

[aisle_sign](../lib/bindings/imgui/examples/aisle_sign.xl)、[bin_label](../lib/bindings/imgui/examples/bin_label.xl)、[carton](../lib/bindings/imgui/examples/carton.xl)、[cold_storage](../lib/bindings/imgui/examples/cold_storage.xl)、[command](../lib/bindings/imgui/examples/command.xl)、[confirm_dispatch](../lib/bindings/imgui/examples/confirm_dispatch.xl)、[controller_monitor](../lib/bindings/imgui/examples/controller_monitor.xl)、[dispatch_columns](../lib/bindings/imgui/examples/dispatch_columns.xl)、[dispatch_menu](../lib/bindings/imgui/examples/dispatch_menu.xl)、[dock_history](../lib/bindings/imgui/examples/dock_history.xl)、[dock_load](../lib/bindings/imgui/examples/dock_load.xl)、[draw_timeline](../lib/bindings/imgui/examples/draw_timeline.xl)、[frame](../lib/bindings/imgui/examples/frame.xl)、[handling_note](../lib/bindings/imgui/examples/handling_note.xl)、[label_clip](../lib/bindings/imgui/examples/label_clip.xl)、[lane_pick](../lib/bindings/imgui/examples/lane_pick.xl)、[light_panel](../lib/bindings/imgui/examples/light_panel.xl)、[load_pages](../lib/bindings/imgui/examples/load_pages.xl)、[loading_bay](../lib/bindings/imgui/examples/loading_bay.xl)、[locate_carton](../lib/bindings/imgui/examples/locate_carton.xl)、[packing_layout](../lib/bindings/imgui/examples/packing_layout.xl)、[packing_proof](../lib/bindings/imgui/examples/packing_proof.xl)、[packing_rows](../lib/bindings/imgui/examples/packing_rows.xl)、[paste_order](../lib/bindings/imgui/examples/paste_order.xl)、[preview_size](../lib/bindings/imgui/examples/preview_size.xl)、[price_fit](../lib/bindings/imgui/examples/price_fit.xl)、[product_picker](../lib/bindings/imgui/examples/product_picker.xl)、[receiving_grid](../lib/bindings/imgui/examples/receiving_grid.xl)、[recount](../lib/bindings/imgui/examples/recount.xl)、[release_load](../lib/bindings/imgui/examples/release_load.xl)、[shipment_tree](../lib/bindings/imgui/examples/shipment_tree.xl)、[shipping_labels](../lib/bindings/imgui/examples/shipping_labels.xl)、[station_colors](../lib/bindings/imgui/examples/station_colors.xl)、[weight_window](../lib/bindings/imgui/examples/weight_window.xl)、[widgets](../lib/bindings/imgui/examples/widgets.xl)、[work_note](../lib/bindings/imgui/examples/work_note.xl)、[zone_font](../lib/bindings/imgui/examples/zone_font.xl)、[zone_sign](../lib/bindings/imgui/examples/zone_sign.xl)

**逐包运行（10）**

[bay_preview](../lib/bindings/imgui/examples/bay_preview.xl)、[desktop](../lib/bindings/imgui/examples/desktop.xl)、[dispatch](../lib/bindings/imgui/examples/dispatch.xl)、[dispatch_board](../lib/bindings/imgui/examples/dispatch_board.xl)、[icon_strip](../lib/bindings/imgui/examples/icon_strip.xl)、[inspection_sample](../lib/bindings/imgui/examples/inspection_sample.xl)、[palette](../lib/bindings/imgui/examples/palette.xl)、[replenishment](../lib/bindings/imgui/examples/replenishment.xl)、[route_heatmap](../lib/bindings/imgui/examples/route_heatmap.xl)、[zone_capture](../lib/bindings/imgui/examples/zone_capture.xl)

## Jieba

版本 2.21.0，共 20 个范例。

**合并目录离线运行（20）**

[bin_code](../lib/bindings/jieba/examples/bin_code.xl)、[cut](../lib/bindings/jieba/examples/cut.xl)、[dictionary](../lib/bindings/jieba/examples/dictionary.xl)、[dictionary_review](../lib/bindings/jieba/examples/dictionary_review.xl)、[dispatch_terms](../lib/bindings/jieba/examples/dispatch_terms.xl)、[highlights](../lib/bindings/jieba/examples/highlights.xl)、[import_terms](../lib/bindings/jieba/examples/import_terms.xl)、[index_text](../lib/bindings/jieba/examples/index_text.xl)、[intake_report](../lib/bindings/jieba/examples/intake_report.xl)、[route_rules](../lib/bindings/jieba/examples/route_rules.xl)、[route_snapshot](../lib/bindings/jieba/examples/route_snapshot.xl)、[route_terms](../lib/bindings/jieba/examples/route_terms.xl)、[scan_fields](../lib/bindings/jieba/examples/scan_fields.xl)、[search_trace](../lib/bindings/jieba/examples/search_trace.xl)、[segments](../lib/bindings/jieba/examples/segments.xl)、[taxonomy](../lib/bindings/jieba/examples/taxonomy.xl)、[term_intake](../lib/bindings/jieba/examples/term_intake.xl)、[ticket_keywords](../lib/bindings/jieba/examples/ticket_keywords.xl)、[unit_labels](../lib/bindings/jieba/examples/unit_labels.xl)、[weight_update](../lib/bindings/jieba/examples/weight_update.xl)

## PDFio

版本 2.21.0，共 21 个范例。

**合并目录离线运行（21）**

[bin_capacity](../lib/bindings/pdf/examples/bin_capacity.xl)、[check_marks](../lib/bindings/pdf/examples/check_marks.xl)、[compose](../lib/bindings/pdf/examples/compose.xl)、[content_audit](../lib/bindings/pdf/examples/content_audit.xl)、[document](../lib/bindings/pdf/examples/document.xl)、[document_options](../lib/bindings/pdf/examples/document_options.xl)、[draw](../lib/bindings/pdf/examples/draw.xl)、[embed_font](../lib/bindings/pdf/examples/embed_font.xl)、[gray_strip](../lib/bindings/pdf/examples/gray_strip.xl)、[image](../lib/bindings/pdf/examples/image.xl)、[inspect](../lib/bindings/pdf/examples/inspect.xl)、[invoice](../lib/bindings/pdf/examples/invoice.xl)、[load_band](../lib/bindings/pdf/examples/load_band.xl)、[merge](../lib/bindings/pdf/examples/merge.xl)、[negative](../lib/bindings/pdf/examples/negative.xl)、[parcel_seals](../lib/bindings/pdf/examples/parcel_seals.xl)、[scan_rows](../lib/bindings/pdf/examples/scan_rows.xl)、[seat_changes](../lib/bindings/pdf/examples/seat_changes.xl)、[stamp_coverage](../lib/bindings/pdf/examples/stamp_coverage.xl)、[stock_heatmap](../lib/bindings/pdf/examples/stock_heatmap.xl)、[stream_output](../lib/bindings/pdf/examples/stream_output.xl)

## Sciter

版本 2.45.1，共 45 个范例。

**合并目录离线运行（2）**

[packing_strip](../lib/bindings/sciter/examples/packing_strip.xl)、[shelf_lights](../lib/bindings/sciter/examples/shelf_lights.xl)

**逐包运行（43）**

[bin_hint](../lib/bindings/sciter/examples/bin_hint.xl)、[capacity_strip](../lib/bindings/sciter/examples/capacity_strip.xl)、[checklist](../lib/bindings/sciter/examples/checklist.xl)、[cold_display](../lib/bindings/sciter/examples/cold_display.xl)、[delivery_quote](../lib/bindings/sciter/examples/delivery_quote.xl)、[dispatch_form](../lib/bindings/sciter/examples/dispatch_form.xl)、[dock_chart](../lib/bindings/sciter/examples/dock_chart.xl)、[dock_limits](../lib/bindings/sciter/examples/dock_limits.xl)、[dock_panel](../lib/bindings/sciter/examples/dock_panel.xl)、[dom](../lib/bindings/sciter/examples/dom.xl)、[dom_attributes](../lib/bindings/sciter/examples/dom_attributes.xl)、[dom_events](../lib/bindings/sciter/examples/dom_events.xl)、[dom_layout](../lib/bindings/sciter/examples/dom_layout.xl)、[dom_selectors](../lib/bindings/sciter/examples/dom_selectors.xl)、[dom_tree](../lib/bindings/sciter/examples/dom_tree.xl)、[enumeration](../lib/bindings/sciter/examples/enumeration.xl)、[functor_release](../lib/bindings/sciter/examples/functor_release.xl)、[icon_catalog](../lib/bindings/sciter/examples/icon_catalog.xl)、[invoke](../lib/bindings/sciter/examples/invoke.xl)、[label_route](../lib/bindings/sciter/examples/label_route.xl)、[label_station](../lib/bindings/sciter/examples/label_station.xl)、[native_functor](../lib/bindings/sciter/examples/native_functor.xl)、[order_quote](../lib/bindings/sciter/examples/order_quote.xl)、[parts_link](../lib/bindings/sciter/examples/parts_link.xl)、[reorder](../lib/bindings/sciter/examples/reorder.xl)、[reorder_tile](../lib/bindings/sciter/examples/reorder_tile.xl)、[resource_loader](../lib/bindings/sciter/examples/resource_loader.xl)、[scale_display](../lib/bindings/sciter/examples/scale_display.xl)、[scan_counter](../lib/bindings/sciter/examples/scan_counter.xl)、[scan_queue](../lib/bindings/sciter/examples/scan_queue.xl)、[shipping_label](../lib/bindings/sciter/examples/shipping_label.xl)、[shipping_queue](../lib/bindings/sciter/examples/shipping_queue.xl)、[stock_bundle](../lib/bindings/sciter/examples/stock_bundle.xl)、[stock_card](../lib/bindings/sciter/examples/stock_card.xl)、[stock_chart](../lib/bindings/sciter/examples/stock_chart.xl)、[stock_labels](../lib/bindings/sciter/examples/stock_labels.xl)、[stock_selection](../lib/bindings/sciter/examples/stock_selection.xl)、[stock_warning](../lib/bindings/sciter/examples/stock_warning.xl)、[trend_chart](../lib/bindings/sciter/examples/trend_chart.xl)、[value_mutation](../lib/bindings/sciter/examples/value_mutation.xl)、[values](../lib/bindings/sciter/examples/values.xl)、[window](../lib/bindings/sciter/examples/window.xl)、[window_configuration](../lib/bindings/sciter/examples/window_configuration.xl)

## 独立 WebView

版本 2.17.0，共 14 个范例。

**合并目录离线运行（1）**

[shipping_fee](../lib/bindings/webview/examples/shipping_fee.xl)

**逐包运行（13）**

[batch_signoff](../lib/bindings/webview/examples/batch_signoff.xl)、[dispatch_manual](../lib/bindings/webview/examples/dispatch_manual.xl)、[expand_label](../lib/bindings/webview/examples/expand_label.xl)、[order_preview](../lib/bindings/webview/examples/order_preview.xl)、[packing_preview](../lib/bindings/webview/examples/packing_preview.xl)、[pick_list](../lib/bindings/webview/examples/pick_list.xl)、[return_count](../lib/bindings/webview/examples/return_count.xl)、[shift_handover](../lib/bindings/webview/examples/shift_handover.xl)、[startup](../lib/bindings/webview/examples/startup.xl)、[stock_balance](../lib/bindings/webview/examples/stock_balance.xl)、[stock_report](../lib/bindings/webview/examples/stock_report.xl)、[synchronous](../lib/bindings/webview/examples/synchronous.xl)、[window](../lib/bindings/webview/examples/window.xl)

## libusb

版本 2.21.1，共 18 个范例。

**合并目录离线运行（2）**

[audio_dropouts](../lib/bindings/libusb/examples/audio_dropouts.xl)、[languages](../lib/bindings/libusb/examples/languages.xl)

**逐包运行（8）**

[context_options](../lib/bindings/libusb/examples/context_options.xl)、[control_setup](../lib/bindings/libusb/examples/control_setup.xl)、[devices](../lib/bindings/libusb/examples/devices.xl)、[event_loop](../lib/bindings/libusb/examples/event_loop.xl)、[logging](../lib/bindings/libusb/examples/logging.xl)、[native_transfer](../lib/bindings/libusb/examples/native_transfer.xl)、[shared_default](../lib/bindings/libusb/examples/shared_default.xl)、[topology](../lib/bindings/libusb/examples/topology.xl)

**模拟设备（8）**

[asynchronous](../lib/bindings/libusb/examples/asynchronous.xl)、[bos](../lib/bindings/libusb/examples/bos.xl)、[bulk_streams](../lib/bindings/libusb/examples/bulk_streams.xl)、[descriptor_deadline](../lib/bindings/libusb/examples/descriptor_deadline.xl)、[device_queries](../lib/bindings/libusb/examples/device_queries.xl)、[hotplug](../lib/bindings/libusb/examples/hotplug.xl)、[storage_inquiry](../lib/bindings/libusb/examples/storage_inquiry.xl)、[synchronous](../lib/bindings/libusb/examples/synchronous.xl)

使用 `python tools/check_extlib_example_index.py` 复核清单。更换候选记录后加 `--write` 更新本页和运行指南中的离线统计。
