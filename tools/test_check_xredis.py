"""Guard the Redis binding surface independently of execution or a release tree."""

import json
from pathlib import Path
import shutil
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

import check_xredis as redis
from inventory_xrt_extlibs import inventory


class RedisMappingTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        body = (redis.PACKAGE / "vendor/xredis.h").read_text(encoding="utf8")
        cls.table = inventory(body.split("#if defined(XREDIS_IMPLEMENTATION) && !defined(XREDIS_IMPLEMENTATION_ONCE)")[0])

    def setUp(self):
        folder = TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.package = Path(folder.name) / "xredis"
        shutil.copytree(redis.PACKAGE, self.package)
        self.manifest = json.loads((self.package / "xlang.package.json").read_bytes())

    def audit(self):
        with patch.object(redis, "PACKAGE", self.package):
            return redis.language_mapping(self.table, self.manifest)

    def reject(self, file, before, after):
        path = self.package / file
        text = path.read_text(encoding="utf8")
        self.assertIn(before, text)
        path.write_text(text.replace(before, after, 1), encoding="utf8")
        with self.assertRaises(ValueError):
            self.audit()

    def test_refresh_seed_span(self):
        self.reject("src/cluster_refresh.xl", '"Host.Data","Host.Size"',
                    '"Host.Data","Slot"')

    def test_refresh_seed_tls(self):
        self.reject("src/cluster_refresh.xl", '"Tls",2,"value"',
                    '"Tls",1,"value"')

    def test_refresh_view_count(self):
        self.reject("native/cluster_refresh.inc", '&refresh->Views, 1, XMEMORY_ACQ_REL) == 1',
                    '&refresh->Views, 1, XMEMORY_ACQ_REL) == 2')

    def test_refresh_cache(self):
        self.reject("native/cluster_refresh.inc", 'xl6RedisClusterNodesRelease(refresh->Nodes);',
                    'xl6RedisClusterNodesRelease(NULL);')

    def test_refresh_discovery(self):
        self.reject("native/cluster_refresh.inc", 'Discover(refresh->Native, map)',
                    'Discover(refresh->Native, NULL)')

    def test_refresh_occupied(self):
        self.reject("native/cluster_refresh.inc", 'if (!prepareRequest(output))',
                    'if (false)')

    def test_refresh_cohort(self):
        self.reject("native/cluster_refresh.inc", 'refresh->Native, force, &output->Future',
                    'refresh->Native, false, &output->Future')

    def test_refresh_snapshot(self):
        self.reject("native/cluster_refresh.inc", '&slot->Pending, &slot->Stale',
                    '&slot->Pending, NULL')

    def test_refresh_origin(self):
        self.reject("native/cluster_refresh.inc", '*host = native.Origin.Host;',
                    '*host = (xbytesview){0};')

    def test_refresh_generation(self):
        self.reject("native/cluster_refresh.inc", 'native.Generation, native.Epoch',
                    'native.Epoch, native.Generation')

    def test_refresh_topology(self):
        self.reject("native/cluster_refresh.inc", 'xl6RedisClusterTopologyRetain(native.Topology, output)',
                    'xl6RedisClusterTopologyRetain(NULL, output)')

    def test_refresh_observed(self):
        self.reject("native/cluster_refresh.inc", 'r->Published, r->StaleAtPublish',
                    'r->StaleAtPublish, r->Published')

    def test_refresh_native(self):
        self.reject("native/cluster_refresh.inc", 'xrtFutureRef(r->Native)',
                    'r->Native')

    def test_refresh_cause(self):
        self.reject("native/cluster_refresh.inc", 'raiseCause(r->Query.Cause)',
                    'raiseCause(NULL)')

    def test_refresh_outcome(self):
        self.reject("src/cluster_refresh.xl", 'func snapshot() as ClusterMap?',
                    'func snapshot() as ClusterTopology?')

    def test_refresh_request(self):
        self.reject("src/cluster_refresh.xl", 'bool force, ClusterRefreshRequest output',
                    'bool force, Request output')

    def test_managed_capacity(self):
        self.reject("native/cluster_client.inc", 'config->MaxRequests, config->MaxCommandBytes',
                    'config->MaxCommandBytes, config->MaxRequests')

    def test_managed_public(self):
        self.reject("native/cluster_client.inc", 'k.MaxSteps, k.RefreshMin',
                    'k.RefreshMin, k.MaxSteps')

    def test_managed_profile(self):
        self.reject("native/cluster_client.inc", 'route->Tls, NULL, NULL',
                    'false, NULL, NULL')

    def test_managed_engine(self):
        self.reject("native/cluster_client.inc", 'client->EngineHandle = xrtValueRetain(handle)',
                    'client->EngineHandle = handle')

    def test_managed_cache(self):
        self.reject("native/cluster_client.inc", 'xl6RedisClusterNodesRelease(client->Nodes);',
                    'xl6RedisClusterNodesRelease(NULL);')

    def test_managed_reference(self):
        self.reject("native/cluster_client.inc", 'xrtAtomic32FetchSub(&client->Views, 1, XMEMORY_ACQ_REL) == 1',
                    'xrtAtomic32FetchSub(&client->Views, 1, XMEMORY_ACQ_REL) == 0')

    def test_managed_slot(self):
        self.reject("native/cluster_client.inc", 'client->Native, slot, args, count, timeout, &request->Future',
                    'client->Native, 0, args, count, timeout, &request->Future')

    def test_managed_sync_budget(self):
        self.reject("native/cluster_client.inc", 'slot, args, count, timeout, &result',
                    'slot, args, count, -1, &result')

    def test_managed_accepted(self):
        self.reject("native/cluster_client.inc", 'if (status == XREDIS_ADMISSION_ACCEPTED) {',
                    'if (status == XREDIS_ADMISSION_ERROR) {')

    def test_managed_future(self):
        self.reject("native/cluster_client.inc", 'request->Future = result.Future;',
                    'request->Future = NULL;')

    def test_managed_wait(self):
        self.reject("native/cluster_client.inc", 'operation->Wait = result.Wait;',
                    'operation->Wait = XWAIT_OK;')

    def test_managed_wait_guard(self):
        self.reject("native/cluster_client.inc", '!request->Future || !operation->Synchronous',
                    '!request->Future')

    def test_managed_seconds(self):
        self.reject("native/cluster_client.inc", 'r->QueueSeconds,',
                    'r->TotalSeconds,')

    def test_managed_native(self):
        self.reject("native/cluster_client.inc", 'xrtFutureRef(r->Native), r->Route.UsedAsking',
                    'r->Native, r->Route.UsedAsking')

    def test_managed_cause(self):
        self.reject("native/cluster_client.inc", 'raiseCause(r->Route.Control.Cause)',
                    'raiseCause(r->Route.Query.Cause)')

    def test_managed_reply(self):
        self.reject("native/cluster_client.inc", 'xl6RedisReplyRetain(r->Route.Query.Reply, output)',
                    'xl6RedisReplyRetain(r->Route.Control.Reply, output)')

    def test_managed_snapshot(self):
        self.reject("native/cluster_client.inc", '&slot->Pending, &slot->Stale',
                    '&slot->Pending, NULL')

    def test_managed_host(self):
        self.reject("native/cluster_client.inc", '*attemptHost = r->Route.AttemptAddress.Host;',
                    '*attemptHost = r->Route.Address.Host;')

    def test_managed_array(self):
        self.reject("src/cluster_client.xl", '"Data","Size",0,"const uint8_t*"',
                    '"Data","Size",1,"const uint8_t*"')

    def test_managed_tls(self):
        self.reject("src/cluster_client.xl", '"Tls",2,"value"',
                    '"Tls",1,"value"')

    def test_managed_invalidate(self):
        self.reject("src/cluster_client.xl", 'func invalidate() as bool',
                    'func invalidate()')

    def test_managed_observer(self):
        self.reject("src/cluster_client.xl", 'func poll() as (c_int,ClusterClientReady)',
                    'func poll() as (c_int,ClusterClientResult)')

    def test_upstream_subset(self):
        mapping, constants, records = self.audit()
        self.assertEqual(len(mapping), 215)
        self.assertEqual(len(constants), 297)
        self.assertEqual(sum(map(len, records.values())), 568)
        self.assertEqual(len(records), 76)
        self.assertEqual(set(mapping), self.table["functions"].keys())
        self.assertEqual(mapping["xredisClusterClientCall"], "ClusterClient.call")
        self.assertEqual(mapping["xredisClusterClientCallSync"], "ClusterClient.callSync")
        self.assertEqual(mapping["xredisClusterClientInvalidate"], "ClusterClient.invalidate")
        self.assertEqual(mapping["xredisClusterMapInfo"], "ClusterMap.info")
        self.assertEqual(mapping["xredisClusterRefreshStart"], "ClusterRefresh.start")
        self.assertEqual(mapping["xredisClusterRefreshDiscover"], "ClusterRefresh.discover")
        self.assertEqual(mapping["xredisClusterRefreshSnapshot"], "ClusterRefresh.snapshot")
        self.assertEqual(mapping["xredisClusterNodesCreate"], "ClusterNodes.open")
        self.assertEqual(mapping["xredisClusterNodesGetPool"], "ClusterNodes.getPool")
        self.assertEqual(mapping["xredisClusterNodesRetire"], "ClusterNodes.retire")
        self.assertEqual(mapping["xredisClusterKeySlot"], "Cluster.keySlot")
        self.assertEqual(mapping["xredisClusterTopologyCreate"], "ClusterTopology.open")
        self.assertEqual(mapping["xredisClusterTopologyLookup"], "ClusterTopology.lookup")
        self.assertEqual(mapping["xredisClusterRouteCreate"], "ClusterRoute.open")
        self.assertEqual(mapping["xredisClusterRouteResultFuture"], "ClusterRoute.resultFuture")
        self.assertEqual(mapping["xredisSentinelDiscoveryCreate"], "SentinelDiscovery.open")
        self.assertEqual(mapping["xredisSentinelDiscoveryTakeClient"], "SentinelDiscovery.takeClient")
        self.assertEqual(mapping["xredisSentinelEventConfigInit"], "Pool.sentinelEventConfigInit")
        self.assertEqual(mapping["xredisSentinelPoolCreate"], "Pool.sentinel")
        self.assertEqual(mapping["xredisSentinelPoolListen"], "Pool.sentinelListen")
        self.assertEqual(mapping["xredisClientTrackingTake"], "Client.trackingTake")
        self.assertEqual(mapping["xredisClientCachingCallAsync"], "Client.cachingCallAsync")
        self.assertEqual(mapping["xredisTrackingEventRead"], "Tracking.eventRead")
        self.assertEqual(mapping["xredisRoleReplicaNext"], "Role.replicaNext")
        self.assertEqual(mapping["xredisSubscriptionSessionCreate"], "SubscriptionSession.open")
        self.assertEqual(mapping["xredisSubscriptionSessionCurrent"], "SubscriptionSession.current")
        self.assertEqual(mapping["xredisSubscriptionSessionRelease"], "SubscriptionSession.release")
        self.assertEqual(mapping["xredisSubscriptionsCreate"], "Subscriptions.open")
        self.assertEqual(mapping["xredisSubscriptionSnapshotAt"], "SubscriptionSnapshot.at")
        self.assertEqual(mapping["xredisSubscriptionReplayCreate"], "SubscriptionReplay.start")
        self.assertEqual(mapping["xredisSubscriptionReplayDestroy"], "SubscriptionReplay.close")
        self.assertEqual(mapping["xredisSubscriberStart"], "Client.subscriberStart")
        self.assertEqual(mapping["xredisSubscriberCommandAsync"], "Client.subscriberCommandAsync")
        self.assertEqual(mapping["xredisSubscriberTakeBatch"], "Client.subscriberTakeBatch")
        self.assertEqual(mapping["xredisPubSubEventRead"], "PubSub.eventRead")
        self.assertEqual(mapping["xredisPubSubPongRead"], "PubSub.pongRead")
        self.assertEqual(mapping["xredisPoolConnect"], "Pool.connect")
        self.assertEqual(mapping["xredisPoolConnectConfigInit"], "Pool.connectConfigInit")
        self.assertEqual(mapping["xredisPoolConnectInfo"], "Pool.connectInfo")
        self.assertEqual(mapping["xredisSharedPoolConnect"], "SharedPool.connect")
        self.assertEqual(mapping["xredisPoolCreate"], "Pool.open")
        self.assertEqual(mapping["xredisSharedPoolCallAsync"], "SharedPool.callAsync")
        self.assertEqual(mapping["xredisLeaseReturn"], "Lease.returnToPool")
        self.assertEqual(mapping["xredisLeaseAskingCall"], "Lease.askingCall")
        self.assertEqual(mapping["xredisLeaseWatchAsync"], "Lease.watchAsync")
        self.assertEqual(mapping["xredisLeaseTransactionAsync"], "Lease.transactionAsync")
        self.assertEqual(mapping["xredisClientTlsDial"], "Client.tlsDial")
        self.assertEqual(mapping["xredisClientTlsAuthDialAddressesV1"], "Client.tlsAuthDialAddressesV1")
        self.assertEqual(mapping["xredisClientTransaction"], "Client.transaction")
        self.assertEqual(mapping["xredisWatchCommitAsync"], "Watch.commitAsync")
        self.assertEqual(mapping["xredisClientDial"], "Client.dial")
        self.assertEqual(mapping["xredisClientDialAddresses"], "Client.dialAddresses")
        self.assertEqual(mapping["xredisClientCallAsync"], "Client.callAsync")
        self.assertEqual(mapping["xredisClientClose"], "Client.close")
        self.assertEqual(mapping["xredisReaderCreate"], "Reader.open")
        self.assertEqual(mapping["xredisReplyRelease"], "Reply.release")

    def test_pubsub_channel_pattern(self):
        self.reject("include/xlang_xredis_pubsub.h", "*pattern = event->Pattern", "*pattern = event->Channel")

    def test_pubsub_wrong_status(self):
        self.reject("include/xlang_xredis_pubsub.h", "return status;", "return status == XREDIS_PUBSUB_EVENT;")

    def test_pubsub_absent_vs_empty(self):
        self.reject("include/xlang_xredis_pubsub.h", "reply, &expected,", "reply, NULL,")

    def test_pubsub_output_lifetime(self):
        self.reject("src/pubsub.xl", '@c_output_view(3,"bytes")', '')

    def test_pubsub_wrong_prefix(self):
        self.reject("src/pubsub.xl", '@c_array_group(3,2,1,"size_t",3)', '@c_array_group(3,2,1,"size_t",2)')

    def test_node_ownership(self):
        self.reject("native/pool.inc", "(*output)->NodeOwned = true;",
                    "(*output)->NodeOwned = false;")

    def test_node_last_owner(self):
        self.reject("native/pool.inc", "if (!pool->NodeOwned) xredisPoolClose(native);",
                    "xredisPoolClose(native);")

    def test_node_recursive_lookup(self):
        self.reject("native/cluster_nodes.inc", "p->Thread == frame.Thread",
                    "false")

    def test_node_factory(self):
        self.reject("native/cluster_nodes.inc", "&view, &current, cache->Handlers.Data",
                    "&view, NULL, cache->Handlers.Data")

    def test_node_tls_key(self):
        self.reject("native/cluster_nodes.inc", "address->Port, address->Slot, address->Tls",
                    "address->Port, address->Slot, false")

    def test_node_defaults(self):
        self.reject("native/cluster_nodes.inc", "config.MaxNodes, config.MaxHostBytes",
                    "config.MaxHostBytes, config.MaxNodes")

    def test_node_config(self):
        self.reject("native/cluster_nodes.inc", "config->RetryMin, config->RetryMax",
                    "config->RetryMax, config->RetryMin")

    def test_node_authorize_eager(self):
        self.reject("src/cluster_nodes.xl", "func(ClusterEndpoint) as bool",
                    "func(ClusterEndpoint) as c_uint")

    def test_node_retained_route(self):
        self.reject("native/cluster_route.inc", "xl6RedisClusterNodesRelease(route->Cache)",
                    "xrtFree(route->Cache)")

    def test_node_route_callback(self):
        self.reject("native/cluster_route.inc", "xredisClusterNodesGetPool, cache->Native",
                    "clusterProvider, route")

    def test_node_expired_slot(self):
        self.reject("native/pool.inc", ".RequestClose = sharedPoolSlotIdle",
                    ".RequestClose = NULL")

    def test_node_drop(self):
        self.reject("native/cluster_nodes.inc", "cache->Owner.Drop(cache->Owner.reference.Data)",
                    "false")

    def test_sentinel_recursion(self):
        self.reject("native/sentinel.inc", ".RequestClose = discoveryIdle",
                    ".RequestClose = NULL")

    def test_sentinel_capture(self):
        self.reject("native/sentinel.inc", "visit(discovery->Factories.Owner.reference, user)",
                    "false")

    def test_cluster_slot_width(self):
        self.reject("src/cluster_topology.xl", "keySlot(bytes key) as c_ushort",
                    "keySlot(bytes key) as c_uint")

    def test_cluster_redirect_port(self):
        self.reject("native/cluster_topology.inc", "redirect.Slot, redirect.Port",
                    "redirect.Port, redirect.Slot")

    def test_cluster_owner(self):
        self.reject("native/cluster_topology.inc", "if (change && !xredisClusterTopologyRetain(topology))",
                    "if (!change)")

    def test_cluster_replace(self):
        self.reject("native/cluster_topology.inc", "status == XREDIS_CLUSTER_VALUE);",
                    "status != XREDIS_CLUSTER_VALUE);")

    def test_cluster_delayed_copy(self):
        self.reject("src/cluster_topology.xl", "@c_result(\"bytes_view\") func host()",
                    "@c_result(\"cstring\") func host()")

    def test_cluster_provider(self):
        self.reject("src/cluster_route.xl", "func(ClusterPoolOffer) as c_uint",
                    "func(ClusterPoolOffer) as c_int")

    def test_cluster_address(self):
        self.reject("native/cluster_route.inc", "address->Port, address->Slot",
                    "address->Slot, address->Port")

    def test_cluster_reentrant_close(self):
        self.reject("native/cluster_route.inc", ".RequestClose = clusterRouteIdle",
                    ".RequestClose = NULL")

    def test_cluster_provider_lifetime(self):
        self.reject("native/cluster_route.inc", "route->Owner.Drop(route->Owner.reference.Data)",
                    "true")

    def test_cluster_pool_transfer(self):
        self.reject("native/cluster_route.inc", "xredisPoolRelease(offer.Selected);",
                    "offer.Selected = NULL;")

    def test_cluster_result_address(self):
        self.reject("native/cluster_route.inc", "*attemptHost = result->AttemptAddress.Host;",
                    "*attemptHost = result->Address.Host;")

    def test_cluster_result_type(self):
        self.reject("native/cluster_route.inc", "clusterNative(future, result.UsedAsking, output)",
                    "clusterNative(future, false, output)")

    def test_cluster_callback_position(self):
        self.reject("src/cluster_route.xl", "@c_owned_callback(6,-1,",
                    "@c_owned_callback(5,-1,")

    def test_sentinel_seed_result(self):
        self.reject("src/sentinel.xl", "func(SentinelSeedAttempt) as c_uint",
                    "func(SentinelSeedAttempt) as bool")

    def test_sentinel_master_endpoint(self):
        self.reject("src/sentinel.xl", "as (c_ushort,bytes?)",
                    "as (c_uint,bytes?)")

    def test_sentinel_seed_timeout(self):
        self.reject("native/sentinel.inc", "{seed, 0, timeout, engine",
                    "{seed, 0, 0, engine")

    def test_sentinel_master_route(self):
        self.reject("native/sentinel.inc", "group->Handlers.Master, &attempt.Start",
                    "group->Handlers.Seed, &attempt.Start")

    def test_sentinel_factory_error(self):
        self.reject("native/sentinel.inc", "xredisClientRelease(attempt->Client);",
                    "")

    def test_sentinel_config(self):
        self.reject("native/sentinel.inc", "service, config->SeedCount",
                    "service, config->PreferredSeed")

    def test_sentinel_result(self):
        self.reject("native/sentinel.inc", "result.Endpoint.Host",
                    "(xbytesview){0}")

    def test_sentinel_one_shot(self):
        self.reject("native/sentinel.inc", "if (!allocateClient(output)) return -1;",
                    "")

    def test_sentinel_pending(self):
        self.reject("src/sentinel.xl", "@factory(1,0,_destroyDiscoveryPending)",
                    "@factory(1,0,_releaseClient)")

    def test_sentinel_deadline(self):
        self.reject("src/sentinel.xl", "func nextWake() as c_double",
                    "func nextWake() as int64")

    def test_sentinel_pool_factory(self):
        self.reject("native/sentinel_pool.inc", "handlers->Seed, handlers->Master",
                    "handlers->Master, handlers->Seed")

    def test_sentinel_pool_status(self):
        self.reject("native/sentinel_pool.inc", "native.RetryMin = options->RetryMin;",
                    "native.RetryMin = options->RetryMax;")

    def test_sentinel_notify(self):
        self.reject("src/pool.xl", '@c_pack_field(7,"Notify",9,"owned_callback")',
                    '@c_pack_field(7,"Notify",8,"owned_callback")')

    def test_sentinel_borrow(self):
        self.reject("native/sentinel_pool.inc", "xl6RedisPoolRetain(event->Pool, output)",
                    "1")

    def test_sentinel_revive(self):
        self.reject("native/pool.inc", "xrtAtomic32FetchAdd(&pool->Storage, 1, XMEMORY_RELAXED);",
                    "")

    def test_sentinel_closing(self):
        self.reject("native/sentinel_pool.inc", "if (group->Pool) releasePoolStorage(group->Pool);",
                    "")

    def test_sentinel_rollback(self):
        self.reject("native/sentinel_pool.inc", "if (status != XREDIS_ADMISSION_ACCEPTED && group)",
                    "if (group)")

    def test_sentinel_published(self):
        self.reject("native/sentinel_pool.inc", "return publishPool(&input, NULL, 0, slot, status);",
                    "return status;")

    def test_sentinel_drop(self):
        self.reject("native/sentinel_pool.inc", "native.Drop = sentinelPoolDrop;",
                    "native.Drop = NULL;")

    def test_sentinel_eventinfo(self):
        self.reject("src/pool.xl", 'extern "xl6RedisSentinelPoolEventInfo"',
                    'extern "xl6RedisSentinelPoolInfo"')

    def test_tracking_target(self):
        self.reject("src/client.xl", "func trackingTake(TrackingPush push)",
                    "func trackingTake(Reply reply)")

    def test_tracking_apply(self):
        self.reject("native/tracking.inc", "count ? prefixes : NULL, count",
                    "NULL, count")

    def test_tracking_setup(self):
        self.reject("native/tracking.inc", "config->Flags, config->Redirect",
                    "config->Redirect, config->Flags")

    def test_tracking_delivery(self):
        self.reject("native/tracking.inc", "&result->Request), result->Sequence",
                    "&result->Request), 0")

    def test_tracking_push_owner(self):
        self.reject("native/tracking.inc", "if (push->Reply) xredisReplyRelease(push->Reply);",
                    "")

    def test_tracking_push_transfer(self):
        self.reject("native/tracking.inc", "push->Reply = NULL;",
                    "")

    def test_tracking_key_index(self):
        self.reject("native/tracking.inc", "event.FirstKey, event.Keys",
                    "event.Keys, event.FirstKey")

    def test_tracking_empty_error(self):
        self.reject("native/tracking.inc", "if (!*found && xrtGetError())",
                    "if (!*found)")

    def test_tracking_async(self):
        self.reject("native/tracking.inc", "xredisClientTrackingCallAsync(client->Native, args, count, timeout",
                    "xredisClientTrackingCallAsync(client->Native, args, count, 0")

    def test_caching_control(self):
        self.reject("native/tracking.inc", "trackingResult(&result->Control)",
                    "trackingResult(&result->Query)")

    def test_caching_request_prefix(self):
        self.reject("native/tracking.inc", "offsetof(xrediscachingresult, Query)",
                    "offsetof(xrediscachingresult, Control)")

    def test_caching_error_reply(self):
        self.reject("native/tracking.inc", "result->Control.Request.Reply",
                    "result->Query.Request.Reply")

    def test_caching_error_cause(self):
        self.reject("native/tracking.inc", "result->Control.Request.Cause",
                    "result->Query.Request.Cause")

    def test_caching_async(self):
        self.reject("native/tracking.inc", "xredisClientCachingCallAsync(client->Native, caching,",
                    "xredisClientCachingCallAsync(client->Native, false,")

    def test_role_read_retention(self):
        self.reject("native/role.inc", "if (!xredisReplyRetain(reply)) return 0;",
                    "")

    def test_role_release(self):
        self.reject("native/role.inc", "if (role->Source) xredisReplyRelease(role->Source);",
                    "")

    def test_role_replicas(self):
        self.reject("native/role.inc", "xredisRoleReplicaNext(&role->Value.Replicas",
                    "xredisRoleReplicaNext(&role->Value.Monitored")

    def test_role_monitored(self):
        self.reject("native/role.inc", "xredisRoleMasterNext(&role->Value.Monitored",
                    "xredisRoleMasterNext(&role->Value.Replicas")

    def test_role_cursor(self):
        self.reject("native/role.inc", "cursor->Next, cursor->Remaining",
                    "cursor->Remaining, cursor->Next")

    def test_role_host(self):
        self.reject("native/role.inc", "*masterHost = value->MasterHost",
                    "*masterHost = value->LinkText")

    def test_role_status(self):
        self.reject("native/role.inc", "replica.Port, replica.Offset",
                    "replica.Offset, replica.Port")

    def test_role_limit(self):
        self.reject("src/role.xl", "@c_ref(1) @c_output(3,1)",
                    "@c_ref(0) @c_output(3,1)")

    def test_role_exhaustion(self):
        self.reject("native/role.inc", "if (!found && xrtGetError())",
                    "if (!found)")

    def test_session_source_required(self):
        self.manifest["artifact"]["xlSources"].remove("src/session.xl")
        with self.assertRaises(ValueError):
            self.audit()

    def test_session_profile(self):
        self.reject("native/session.inc", "config->RetryMin, config->RetryMax", "config->RetryMax, config->RetryMin")

    def test_session_group_lifetime(self):
        self.reject("src/session.xl", '@c_pack_callback_group(5,"Data",6)', '@c_pack_callback_group(5,"Data",5)')

    def test_session_factory_route(self):
        self.reject("src/session.xl", 'extern "xl6RedisAttemptDial"', 'extern "xl6RedisAttemptDialAddresses"')

    def test_session_acceptance(self):
        self.reject("native/session.inc", "*output = current.Client;", "*output = NULL;")

    def test_session_rollback(self):
        self.reject("native/session.inc", "if (held) (void)owner->Drop", "if (false) (void)owner->Drop")

    def test_session_info_copy(self):
        self.reject("native/session.inc", "*output = *event->Info;", "")

    def test_session_event_retain(self):
        self.reject("native/session.inc", "xl6RedisSubscriptionSessionRetain(event->Session, output)", "0")

    def test_session_callback_error(self):
        self.reject("native/session.inc", "xl6CallbackFailureRecordV1(result)", "(void)result")

    def test_session_release(self):
        self.reject("native/session.inc", "releaseSessionStorage(session);", "")

    def test_session_reuse(self):
        self.reject("native/session.inc", "if (generation->Client) {", "if (false) {")

    def test_session_current_release(self):
        self.reject("native/session.inc", "xredisClientRelease(generation->Client)", "xredisClientClose(generation->Client)")

    def test_session_current_identity(self):
        self.reject("src/session.xl", 'extern "Generation" @c_field', 'extern "Revision" @c_field')

    def test_recovery_source_required(self):
        self.manifest["artifact"]["xlSources"].remove("src/subscriptions.xl")
        with self.assertRaises(ValueError):
            self.audit()

    def test_recovery_revision_output(self):
        self.reject("include/xlang_xredis_subscriptions.h", "*revision = 0;", "")

    def test_recovery_snapshot_end(self):
        self.reject("include/xlang_xredis_subscriptions.h", "*found ? view.Name : (xbytesview){0}", "view.Name")

    def test_recovery_snapshot_copy(self):
        self.reject("src/subscriptions.xl", '@c_output_view(4,"bytes")', '@c_output_view(4,"text")')

    def test_recovery_overwrite(self):
        self.reject("native/subscriptions.inc", "if (replay->Native)", "if (false)")

    def test_recovery_pending_owner(self):
        self.reject("native/subscriptions.inc", "if (!replay->Native || request->Future)", "if (!replay->Native)")

    def test_recovery_reply_lifetime(self):
        self.reject("native/subscriptions.inc", "xl6RedisReplyRetain(result.ErrorReply, output)", "0")

    def test_recovery_cause(self):
        self.reject("native/subscriptions.inc", "raiseCause(result.Cause)", "true")

    def test_recovery_acknowledged(self):
        self.reject("native/subscriptions.inc", "result.Acknowledged, result.Batches", "result.Batches, result.Acknowledged")

    def test_recovery_release(self):
        self.reject("native/subscriptions.inc", "xredisSubscriptionReplayDestroy(replay->Native)", "(void)replay")

    def test_subscriber_dependency(self):
        self.manifest["artifact"]["xrtModules"].remove("XRT_MODULE_HASH64")
        with self.assertRaises(ValueError):
            self.audit()

    def test_subscriber_borrowed_request(self):
        self.reject("src/client.xl", "SubscriberRequest result", "Request result")

    def test_subscriber_mode_rejection(self):
        self.reject("native/subscriber.inc", "*admission != XREDIS_ADMISSION_ERROR", "*admission == 0")

    def test_subscriber_signal_not_request(self):
        self.reject("src/subscriber.xl", "_destroySubscriberReadable) func allocate() as SubscriberReadable",
                    "_destroySubscriberReadable) func allocate() as SubscriberReadable\n    func reply() as Reply?")

    def test_subscriber_error_owner(self):
        self.reject("native/subscriber.inc", "signal->AdmissionError = xrtTakeError()", "signal->AdmissionError = NULL")

    def test_subscriber_counts(self):
        self.reject("native/subscriber.inc", "result->ShardSubscriptions", "result->Subscriptions")

    def test_subscriber_batch_reuse(self):
        self.reject("native/subscriber.inc", "if (batch->Pending)", "if (batch->Pending > 1)")

    def test_subscriber_batch_overflow(self):
        self.reject("native/subscriber.inc", "SIZE_MAX - sizeof(**output)", "SIZE_MAX")

    def test_subscriber_batch_transfer(self):
        self.reject("native/subscriber.inc", "*output = batch->Replies[batch->Head++]", "*output = batch->Replies[0]")

    def test_subscriber_batch_clear(self):
        self.reject("native/subscriber.inc", "xredisReplyRelease(batch->Replies[batch->Head++])", "++batch->Head")

    def test_native_reader_missing(self):
        self.manifest["artifact"]["cSources"].remove("native/reader.c")
        with self.assertRaises(ValueError):
            self.audit()

    def test_each_field_in_a_declaration(self):
        fields = ["size_t Members, Live, Idle, Leased, Pending", "void (*Done)(void*, int), (*Drop)(void*)",
                  "unsigned A[LENGTH(1,2)], B[8]"]
        self.assertEqual(list(redis.field_names(fields)),
                         ["Members", "Live", "Idle", "Leased", "Pending", "Done", "Drop", "A", "B"])

    def test_attempt_escape(self):
        self.reject("src/pool.xl", '@lifetime("callback")', '@lifetime("owned")')

    def test_attempt_timeout(self):
        self.reject("native/pool.inc", "setup.Timeout = attempt->Timeout", "setup.Timeout = -1")

    def test_factory_rollback(self):
        self.reject("native/pool.inc", "freeFactory(native->Data)", "dropFactory(native->Data)")

    def test_factory_pack(self):
        self.reject("src/pool.xl", '@c_pack_callback_group(6,"Data",7)', '@c_pack_callback_group(6,"Data",6)')

    def test_attempt_tls(self):
        self.reject("native/pool.inc", "visitTlsAuthDialV1)", "visitTlsAuthConnectV1)")

    def test_attempt_dial_owner(self):
        self.reject("native/pool.inc", "finishResolver(&attempt->Client", "finishResolver(NULL")

    def test_pool_earlier_field(self):
        self.reject("src/pool.xl", "c_size Live", "c_size Other")

    def test_pool_claim_release(self):
        self.reject("native/client.c", "!xrtAtomic32Load(&client->Pooled, XMEMORY_ACQUIRE)", "true")

    def test_pool_commit(self):
        self.reject("native/pool.inc", "xrtAtomic32Store(&clients[i]->Pooled, 1", "xrtAtomic32Store(&clients[i]->Pooled, 0")

    def test_pool_slot_rollback(self):
        self.reject("native/pool.inc", "xl6RedisPoolRelease(slot->Pending)", "xrtFree(slot->Pending)")

    def test_pool_slot_type(self):
        self.reject("src/pool.xl", "SharedPoolSlot result", "PoolSlot result")

    def test_pool_pin(self):
        self.reject("src/pool.xl", '"view_raw"', '"value"')

    def test_lease_retention(self):
        self.reject("native/pool.inc", "xl6RedisLeaseRetain(result->Lease, output)", "0")

    def test_lease_terminal(self):
        self.reject("src/pool.xl", '"xredisLeaseReturn"', '"xredisLeaseAbort"')

    def test_asking_query_prefix(self):
        self.reject("native/pool.inc", "offsetof(xredisaskingresult, Query)", "offsetof(xredisaskingresult, Control)")

    def test_asking_control_reply(self):
        self.reject("native/pool.inc", "xl6RedisReplyRetain(result->Control.Reply, output)", "0")

    def test_tls_context(self):
        self.reject("native/client.c", "xrtValueObjectGet(context, key)", "NULL")

    def test_tls_verification_name(self):
        self.reject("native/client.c", "VerifyName = call->VerifyName", "VerifyName = call->ServerName")

    def test_tls_snapshot(self):
        self.reject("native/client.c", "options->WriteBytes", "options->MaxMetadataBytes")

    def test_tls_identity(self):
        self.reject("native/client.c", "call->Identity = signer.raw", "call->Identity = NULL")

    def test_tls_certificate_policy(self):
        self.reject("native/client.c", "options->RequireCertificate", "false")

    def test_tls_auth_order(self):
        self.reject("src/client.xl", "ClientTlsAuthConfigV1 auth, TlsIdentity identity", "TlsIdentity identity")

    def test_tls_factory_index(self):
        self.reject("src/client.xl", "@factory(16,0,_releaseClient)", "@factory(15,0,_releaseClient)")

    def test_tls_dns_retention(self):
        self.reject("native/client.c", "reserveResolver(endpoint.raw)", "NULL")

    def test_tls_stream_fields(self):
        self.reject("src/client.xl", "c_size AsyncBytesLimit", "c_size AsyncCountLimit")

    def test_float_dependency_missing(self):
        self.manifest["artifact"]["xrtModules"].remove("XRT_MODULE_NUMBER_FLOAT")
        with self.assertRaises(ValueError):
            self.audit()

    def test_execution_scope_missing(self):
        self.manifest["artifact"]["runtimeSymbols"].remove("xl6ExecutionResourceLeaveV1")
        with self.assertRaisesRegex(ValueError, "runtime symbols"):
            self.audit()

    def test_reply_call(self):
        self.reject("include/xlang_xredis_reply.h", "xredisReplyReaderFeed(", "xredisReaderFeed(")

    def test_reply_metadata(self):
        self.reject("include/xlang_xredis_reply.h", "node.Next, node.Attributes", "node.Attributes, node.Next")

    def test_size_field(self):
        self.reject("src/reply.xl", "c_size PartialNodes", "c_size Nodes")

    def test_event_escape(self):
        self.reject("src/reader.xl", '@lifetime("callback")', '@lifetime("owned")')

    def test_callback_trace(self):
        self.reject("native/reader.c", ".TraceRaw = traceReader", ".TraceRaw = NULL")

    def test_callback_drop(self):
        self.reject("native/reader.c", "reader->Owner.Drop(", "reader->Owner.Hold(")

    def test_close_during_feed(self):
        self.reject("native/reader.c", ".RequestClose = idle", ".RequestClose = NULL")

    def test_status_omitted(self):
        self.reject("src/reply.xl", "XREDIS_REPLY_YIELD", "XREDIS_REPLY_MORE")

    def test_borrowed_bytes(self):
        self.reject("src/reply.xl", '@c_output_view(3,"bytes")', "")

    def test_admission(self):
        self.reject("native/client.c", "xredisClientCallAsync(", "xredisClientCall(")

    def test_command_width_overflow(self):
        self.reject("native/client.c", "widths[i] > argc - offset", "widths[i] + offset > argc")

    def test_command_unused_suffix(self):
        self.reject("native/client.c", "offset == argc", "offset <= argc")

    def test_watch_retained(self):
        self.reject("native/client.c", "xredisWatchRetain(result->Watch)", "true")

    def test_queue_error_retained(self):
        self.reject("native/client.c", "xl6RedisReplyRetain(result->QueueError, output)", "0")

    def test_transaction_policy(self):
        self.reject("src/client.xl", "xl6RedisTransactionRequestPolicy", "xl6RedisRequestPolicy")

    def test_transaction_sync_default(self):
        self.reject("include/xlang_xredis_client.h", "TransactionDefault xl6RedisClientTransaction\n",
                    "TransactionDefault xl6RedisClientTransactionAsync\n")

    def test_watch_abort(self):
        self.reject("src/client.xl", '"xredisWatchAbort"', '"xredisWatchRelease"')

    def test_dial_defaults(self):
        self.reject("src/client.xl", '@c_null(6,"const xredisclientdialconfig*")', "")

    def test_dial_resolver_lifetime(self):
        self.reject("native/client.c", "XFUTURE_WATCH_PENDING", "XFUTURE_WATCH_READY")

    def test_dial_resource(self):
        self.reject("native/client.c", "xl6ExecutionResourceReleaseV1(owner->Resource)", "xrtFree(owner->Resource)")

    def test_dial_family(self):
        self.reject("src/client.xl", "XNET_FAMILY_IPV6 = 6", "XNET_FAMILY_IPV6 = 4")

    def test_dial_view(self):
        self.reject("src/client.xl", "@c_text_view(2)", "@c_text_view(1)")

    def test_close_is_not_release(self):
        self.reject("src/client.xl", '"xl6RedisClientClose"', '"xl6RedisClientRelease"')

    def test_single_owner(self):
        self.reject("native/client.c", "1, XMEMORY_ACQ_REL) == 1", "1, XMEMORY_ACQ_REL) != 1")

    def test_hello_retained(self):
        self.reject("native/client.c", "xl6RedisReplyRetain(result->Hello, output)", "0")

    def test_credential_view_order(self):
        self.reject("native/client.c", "username, password,", "password, username,")

    def test_stream_alias(self):
        self.reject("include/xlang_xredis_client.h", "typedef xnetstreamconfig", "typedef int")

    def test_stream_fields(self):
        self.reject("src/client.xl", "bool NoDelay", "bool Delay")

    def test_deadline(self):
        self.reject("native/client.c", "count, timeout, &request->Future", "count, -1, &request->Future")

    def test_outcome(self):
        self.reject("native/client.c", "result->Delivery,", "result->Status,")

    def test_native_wait_status(self):
        self.reject("src/client.xl", "XWAIT_TIMEOUT = 1", "XWAIT_TIMEOUT = 0")


if __name__ == "__main__":
    unittest.main()
