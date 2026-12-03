// Host unit tests for Sonos SOAP envelope building (components/sonos/sonos_soap.c).
#include <string.h>
#include "unity.h"
#include "sonos_soap.h"

void setUp(void) {}
void tearDown(void) {}

#define CTRL_CAP 64
#define ACTION_CAP 96
#define BODY_CAP 1024

// ── generic builder ──────────────────────────────────────────────────────
void test_build_control_path_per_service(void) {
    char ctrl[CTRL_CAP], sa[ACTION_CAP], body[BODY_CAP];
    sonos_soap_arg_t args[] = {{"InstanceID", "0"}};

    TEST_ASSERT_TRUE(sonos_soap_build(SONOS_SVC_AVTRANSPORT, "Play", args, 1,
                                       ctrl, sizeof(ctrl), sa, sizeof(sa), body, sizeof(body)) > 0);
    TEST_ASSERT_EQUAL_STRING("/MediaRenderer/AVTransport/Control", ctrl);

    TEST_ASSERT_TRUE(sonos_soap_build(SONOS_SVC_RENDERINGCONTROL, "GetVolume", args, 1,
                                       ctrl, sizeof(ctrl), sa, sizeof(sa), body, sizeof(body)) > 0);
    TEST_ASSERT_EQUAL_STRING("/MediaRenderer/RenderingControl/Control", ctrl);

    TEST_ASSERT_TRUE(sonos_soap_build(SONOS_SVC_CONTENTDIRECTORY, "Browse", args, 1,
                                       ctrl, sizeof(ctrl), sa, sizeof(sa), body, sizeof(body)) > 0);
    TEST_ASSERT_EQUAL_STRING("/MediaServer/ContentDirectory/Control", ctrl);
}

void test_build_soapaction_header(void) {
    char ctrl[CTRL_CAP], sa[ACTION_CAP], body[BODY_CAP];
    sonos_soap_arg_t args[] = {{"InstanceID", "0"}};
    TEST_ASSERT_TRUE(sonos_soap_build(SONOS_SVC_AVTRANSPORT, "Play", args, 1,
                                       ctrl, sizeof(ctrl), sa, sizeof(sa), body, sizeof(body)) > 0);
    TEST_ASSERT_EQUAL_STRING("\"urn:schemas-upnp-org:service:AVTransport:1#Play\"", sa);
}

void test_build_envelope_contains_args_and_action(void) {
    char ctrl[CTRL_CAP], sa[ACTION_CAP], body[BODY_CAP];
    sonos_soap_arg_t args[] = {{"InstanceID", "0"}, {"DesiredVolume", "37"}};
    int n = sonos_soap_build(SONOS_SVC_RENDERINGCONTROL, "SetVolume", args, 2,
                              ctrl, sizeof(ctrl), sa, sizeof(sa), body, sizeof(body));
    TEST_ASSERT_TRUE(n > 0);
    TEST_ASSERT_EQUAL_INT((int)strlen(body), n);
    TEST_ASSERT_NOT_NULL(strstr(body, "<u:SetVolume xmlns:u=\"urn:schemas-upnp-org:service:RenderingControl:1\">"));
    TEST_ASSERT_NOT_NULL(strstr(body, "<InstanceID>0</InstanceID>"));
    TEST_ASSERT_NOT_NULL(strstr(body, "<DesiredVolume>37</DesiredVolume>"));
    TEST_ASSERT_NOT_NULL(strstr(body, "</u:SetVolume>"));
    TEST_ASSERT_NOT_NULL(strstr(body, "<s:Envelope"));
}

void test_build_escapes_arg_values(void) {
    char ctrl[CTRL_CAP], sa[ACTION_CAP], body[BODY_CAP];
    sonos_soap_arg_t args[] = {{"Title", "Tom & Jerry's \"Show\" <live>"}};
    int n = sonos_soap_build(SONOS_SVC_AVTRANSPORT, "SetAVTransportURI", args, 1,
                              ctrl, sizeof(ctrl), sa, sizeof(sa), body, sizeof(body));
    TEST_ASSERT_TRUE(n > 0);
    TEST_ASSERT_NOT_NULL(strstr(body,
        "<Title>Tom &amp; Jerry&apos;s &quot;Show&quot; &lt;live&gt;</Title>"));
}

void test_build_too_small_body_returns_minus_one(void) {
    char ctrl[CTRL_CAP], sa[ACTION_CAP], tiny[8];
    sonos_soap_arg_t args[] = {{"InstanceID", "0"}};
    int n = sonos_soap_build(SONOS_SVC_AVTRANSPORT, "Play", args, 1,
                              ctrl, sizeof(ctrl), sa, sizeof(sa), tiny, sizeof(tiny));
    TEST_ASSERT_EQUAL_INT(-1, n);
}

void test_build_too_small_ctrl_path_returns_minus_one(void) {
    char tiny[4], sa[ACTION_CAP], body[BODY_CAP];
    sonos_soap_arg_t args[] = {{"InstanceID", "0"}};
    int n = sonos_soap_build(SONOS_SVC_AVTRANSPORT, "Play", args, 1,
                              tiny, sizeof(tiny), sa, sizeof(sa), body, sizeof(body));
    TEST_ASSERT_EQUAL_INT(-1, n);
}

void test_build_too_small_soapaction_returns_minus_one(void) {
    char ctrl[CTRL_CAP], tiny[4], body[BODY_CAP];
    sonos_soap_arg_t args[] = {{"InstanceID", "0"}};
    int n = sonos_soap_build(SONOS_SVC_AVTRANSPORT, "Play", args, 1,
                              ctrl, sizeof(ctrl), tiny, sizeof(tiny), body, sizeof(body));
    TEST_ASSERT_EQUAL_INT(-1, n);
}

// A buffer of exactly the needed length must succeed; one byte less must fail.
void test_build_exact_capacity_boundaries(void) {
    char ctrl[CTRL_CAP], sa[ACTION_CAP], body[BODY_CAP];
    sonos_soap_arg_t args[] = {{"InstanceID", "0"}};
    int n = sonos_soap_build(SONOS_SVC_AVTRANSPORT, "Play", args, 1,
                              ctrl, sizeof(ctrl), sa, sizeof(sa), body, sizeof(body));
    TEST_ASSERT_TRUE(n > 0);
    size_t ctrl_len = strlen(ctrl), sa_len = strlen(sa);

    char exact_body[BODY_CAP];
    TEST_ASSERT_EQUAL_INT(n, sonos_soap_build(SONOS_SVC_AVTRANSPORT, "Play", args, 1,
                                               ctrl, ctrl_len + 1, sa, sa_len + 1,
                                               exact_body, (size_t)n + 1));
    TEST_ASSERT_EQUAL_STRING(body, exact_body);

    TEST_ASSERT_EQUAL_INT(-1, sonos_soap_build(SONOS_SVC_AVTRANSPORT, "Play", args, 1,
                                                ctrl, ctrl_len, sa, sa_len + 1,
                                                exact_body, (size_t)n + 1));
    TEST_ASSERT_EQUAL_INT(-1, sonos_soap_build(SONOS_SVC_AVTRANSPORT, "Play", args, 1,
                                                ctrl, ctrl_len + 1, sa, sa_len,
                                                exact_body, (size_t)n + 1));
    TEST_ASSERT_EQUAL_INT(-1, sonos_soap_build(SONOS_SVC_AVTRANSPORT, "Play", args, 1,
                                                ctrl, ctrl_len + 1, sa, sa_len + 1,
                                                exact_body, (size_t)n));
}

void test_object_id_per_list_kind(void) {
    TEST_ASSERT_EQUAL_STRING("FV:2", sonos_soap_object_id(SONOS_LIST_FAVORITES));
    TEST_ASSERT_EQUAL_STRING("SQ:", sonos_soap_object_id(SONOS_LIST_PLAYLISTS));
    TEST_ASSERT_EQUAL_STRING("Q:0", sonos_soap_object_id(SONOS_LIST_QUEUE));
}

// ── named builders: each must call the generic path, so smoke-check output ──
void test_set_volume_builder(void) {
    char ctrl[CTRL_CAP], sa[ACTION_CAP], body[BODY_CAP];
    int n = sonos_soap_set_volume(37, ctrl, sizeof(ctrl), sa, sizeof(sa), body, sizeof(body));
    TEST_ASSERT_TRUE(n > 0);
    TEST_ASSERT_EQUAL_STRING("/MediaRenderer/RenderingControl/Control", ctrl);
    TEST_ASSERT_EQUAL_STRING("\"urn:schemas-upnp-org:service:RenderingControl:1#SetVolume\"", sa);
    TEST_ASSERT_NOT_NULL(strstr(body, "<DesiredVolume>37</DesiredVolume>"));
    TEST_ASSERT_NOT_NULL(strstr(body, "<Channel>Master</Channel>"));
}

void test_get_volume_builder(void) {
    char ctrl[CTRL_CAP], sa[ACTION_CAP], body[BODY_CAP];
    int n = sonos_soap_get_volume(ctrl, sizeof(ctrl), sa, sizeof(sa), body, sizeof(body));
    TEST_ASSERT_TRUE(n > 0);
    TEST_ASSERT_EQUAL_STRING("\"urn:schemas-upnp-org:service:RenderingControl:1#GetVolume\"", sa);
    TEST_ASSERT_NOT_NULL(strstr(body, "<Channel>Master</Channel>"));
}

void test_set_mute_builder(void) {
    char ctrl[CTRL_CAP], sa[ACTION_CAP], body[BODY_CAP];
    int n = sonos_soap_set_mute(true, ctrl, sizeof(ctrl), sa, sizeof(sa), body, sizeof(body));
    TEST_ASSERT_TRUE(n > 0);
    TEST_ASSERT_NOT_NULL(strstr(body, "<DesiredMute>1</DesiredMute>"));
}

void test_play_pause_next_previous_builders(void) {
    char ctrl[CTRL_CAP], sa[ACTION_CAP], body[BODY_CAP];
    TEST_ASSERT_TRUE(sonos_soap_play(ctrl, sizeof(ctrl), sa, sizeof(sa), body, sizeof(body)) > 0);
    TEST_ASSERT_EQUAL_STRING("\"urn:schemas-upnp-org:service:AVTransport:1#Play\"", sa);
    TEST_ASSERT_TRUE(sonos_soap_pause(ctrl, sizeof(ctrl), sa, sizeof(sa), body, sizeof(body)) > 0);
    TEST_ASSERT_EQUAL_STRING("\"urn:schemas-upnp-org:service:AVTransport:1#Pause\"", sa);
    TEST_ASSERT_TRUE(sonos_soap_next(ctrl, sizeof(ctrl), sa, sizeof(sa), body, sizeof(body)) > 0);
    TEST_ASSERT_EQUAL_STRING("\"urn:schemas-upnp-org:service:AVTransport:1#Next\"", sa);
    TEST_ASSERT_TRUE(sonos_soap_previous(ctrl, sizeof(ctrl), sa, sizeof(sa), body, sizeof(body)) > 0);
    TEST_ASSERT_EQUAL_STRING("\"urn:schemas-upnp-org:service:AVTransport:1#Previous\"", sa);
}

void test_set_av_transport_uri_builder(void) {
    char ctrl[CTRL_CAP], sa[ACTION_CAP], body[BODY_CAP];
    int n = sonos_soap_set_av_transport_uri("x-sonos-spotify:track123", "<DIDL-Lite>frag</DIDL-Lite>",
                                             ctrl, sizeof(ctrl), sa, sizeof(sa), body, sizeof(body));
    TEST_ASSERT_TRUE(n > 0);
    TEST_ASSERT_NOT_NULL(strstr(body, "<CurrentURI>x-sonos-spotify:track123</CurrentURI>"));
    TEST_ASSERT_NOT_NULL(strstr(body, "<CurrentURIMetaData>&lt;DIDL-Lite&gt;frag&lt;/DIDL-Lite&gt;</CurrentURIMetaData>"));
}

// AddURIToQueue: the action a saved queue's own file:///jffs/settings/savedqueues.rsq#n uri
// goes to instead of SetAVTransportURI (which refuses it outright) — see sonos_ctl_action.c.
void test_add_uri_to_queue_builder(void) {
    char ctrl[CTRL_CAP], sa[ACTION_CAP], body[BODY_CAP];
    int n = sonos_soap_add_uri_to_queue("file:///jffs/settings/savedqueues.rsq#9",
                                         "<DIDL-Lite>frag</DIDL-Lite>",
                                         ctrl, sizeof(ctrl), sa, sizeof(sa), body, sizeof(body));
    TEST_ASSERT_TRUE(n > 0);
    TEST_ASSERT_EQUAL_STRING("/MediaRenderer/AVTransport/Control", ctrl);
    TEST_ASSERT_EQUAL_STRING("\"urn:schemas-upnp-org:service:AVTransport:1#AddURIToQueue\"", sa);
    TEST_ASSERT_NOT_NULL(strstr(body,
        "<EnqueuedURI>file:///jffs/settings/savedqueues.rsq#9</EnqueuedURI>"));
    TEST_ASSERT_NOT_NULL(strstr(body,
        "<EnqueuedURIMetaData>&lt;DIDL-Lite&gt;frag&lt;/DIDL-Lite&gt;</EnqueuedURIMetaData>"));
    TEST_ASSERT_NOT_NULL(strstr(body, "<DesiredFirstTrackNumberEnqueued>0</DesiredFirstTrackNumberEnqueued>"));
    TEST_ASSERT_NOT_NULL(strstr(body, "<EnqueueAsNext>0</EnqueueAsNext>"));
}

void test_remove_all_tracks_from_queue_builder(void) {
    char ctrl[CTRL_CAP], sa[ACTION_CAP], body[BODY_CAP];
    int n = sonos_soap_remove_all_tracks_from_queue(ctrl, sizeof(ctrl), sa, sizeof(sa), body, sizeof(body));
    TEST_ASSERT_TRUE(n > 0);
    TEST_ASSERT_EQUAL_STRING(
        "\"urn:schemas-upnp-org:service:AVTransport:1#RemoveAllTracksFromQueue\"", sa);
    TEST_ASSERT_NOT_NULL(strstr(body, "<InstanceID>0</InstanceID>"));
}

// Seek(Unit=TRACK_NR): the step that starts playback at the track AddURIToQueue just enqueued,
// instead of wherever the queue's position was left.
void test_seek_track_builder(void) {
    char ctrl[CTRL_CAP], sa[ACTION_CAP], body[BODY_CAP];
    int n = sonos_soap_seek_track(3, ctrl, sizeof(ctrl), sa, sizeof(sa), body, sizeof(body));
    TEST_ASSERT_TRUE(n > 0);
    TEST_ASSERT_EQUAL_STRING("/MediaRenderer/AVTransport/Control", ctrl);
    TEST_ASSERT_EQUAL_STRING("\"urn:schemas-upnp-org:service:AVTransport:1#Seek\"", sa);
    TEST_ASSERT_NOT_NULL(strstr(body, "<Unit>TRACK_NR</Unit>"));
    TEST_ASSERT_NOT_NULL(strstr(body, "<Target>3</Target>"));
}

void test_get_transport_info_and_position_info_builders(void) {
    char ctrl[CTRL_CAP], sa[ACTION_CAP], body[BODY_CAP];
    TEST_ASSERT_TRUE(sonos_soap_get_transport_info(ctrl, sizeof(ctrl), sa, sizeof(sa), body, sizeof(body)) > 0);
    TEST_ASSERT_EQUAL_STRING("\"urn:schemas-upnp-org:service:AVTransport:1#GetTransportInfo\"", sa);
    TEST_ASSERT_TRUE(sonos_soap_get_position_info(ctrl, sizeof(ctrl), sa, sizeof(sa), body, sizeof(body)) > 0);
    TEST_ASSERT_EQUAL_STRING("\"urn:schemas-upnp-org:service:AVTransport:1#GetPositionInfo\"", sa);
}

void test_get_media_info_builder(void) {
    char ctrl[CTRL_CAP], sa[ACTION_CAP], body[BODY_CAP];
    TEST_ASSERT_TRUE(sonos_soap_get_media_info(ctrl, sizeof(ctrl), sa, sizeof(sa), body, sizeof(body)) > 0);
    TEST_ASSERT_EQUAL_STRING("\"urn:schemas-upnp-org:service:AVTransport:1#GetMediaInfo\"", sa);
}

// GetZoneGroupState takes no arguments and lives on ZoneGroupTopology, not AVTransport.
void test_get_zone_group_state_builder(void) {
    char ctrl[CTRL_CAP], sa[ACTION_CAP], body[BODY_CAP];
    int n = sonos_soap_get_zone_group_state(ctrl, sizeof(ctrl), sa, sizeof(sa), body, sizeof(body));
    TEST_ASSERT_TRUE(n > 0);
    TEST_ASSERT_EQUAL_STRING("/ZoneGroupTopology/Control", ctrl);
    TEST_ASSERT_EQUAL_STRING(
        "\"urn:schemas-upnp-org:service:ZoneGroupTopology:1#GetZoneGroupState\"", sa);
    TEST_ASSERT_NOT_NULL(strstr(body,
        "<u:GetZoneGroupState xmlns:u=\"urn:schemas-upnp-org:service:ZoneGroupTopology:1\">"
        "</u:GetZoneGroupState>"));
}

void test_browse_builder(void) {
    char ctrl[CTRL_CAP], sa[ACTION_CAP], body[BODY_CAP];
    int n = sonos_soap_browse("FV:2", 0, 100, ctrl, sizeof(ctrl), sa, sizeof(sa), body, sizeof(body));
    TEST_ASSERT_TRUE(n > 0);
    TEST_ASSERT_EQUAL_STRING("/MediaServer/ContentDirectory/Control", ctrl);
    TEST_ASSERT_EQUAL_STRING("\"urn:schemas-upnp-org:service:ContentDirectory:1#Browse\"", sa);
    TEST_ASSERT_NOT_NULL(strstr(body, "<ObjectID>FV:2</ObjectID>"));
    TEST_ASSERT_NOT_NULL(strstr(body, "<StartingIndex>0</StartingIndex>"));
    TEST_ASSERT_NOT_NULL(strstr(body, "<RequestedCount>100</RequestedCount>"));
    TEST_ASSERT_NOT_NULL(strstr(body, "<BrowseFlag>BrowseDirectChildren</BrowseFlag>"));
}

void test_get_mute_builder(void) {
    char ctrl[CTRL_CAP], sa[ACTION_CAP], body[BODY_CAP];
    int n = sonos_soap_get_mute(ctrl, sizeof(ctrl), sa, sizeof(sa), body, sizeof(body));
    TEST_ASSERT_TRUE(n > 0);
    TEST_ASSERT_EQUAL_STRING("\"urn:schemas-upnp-org:service:RenderingControl:1#GetMute\"", sa);
    TEST_ASSERT_NOT_NULL(strstr(body, "<Channel>Master</Channel>"));
}

void test_become_coordinator_builder(void) {
    char ctrl[CTRL_CAP], sa[ACTION_CAP], body[BODY_CAP];
    int n = sonos_soap_become_coordinator(ctrl, sizeof(ctrl), sa, sizeof(sa), body, sizeof(body));
    TEST_ASSERT_TRUE(n > 0);
    TEST_ASSERT_EQUAL_STRING("/MediaRenderer/AVTransport/Control", ctrl);
    TEST_ASSERT_EQUAL_STRING(
        "\"urn:schemas-upnp-org:service:AVTransport:1#BecomeCoordinatorOfStandaloneGroup\"", sa);
    TEST_ASSERT_NOT_NULL(strstr(body, "<InstanceID>0</InstanceID>"));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_build_control_path_per_service);
    RUN_TEST(test_build_soapaction_header);
    RUN_TEST(test_build_envelope_contains_args_and_action);
    RUN_TEST(test_build_escapes_arg_values);
    RUN_TEST(test_build_too_small_body_returns_minus_one);
    RUN_TEST(test_build_too_small_ctrl_path_returns_minus_one);
    RUN_TEST(test_build_too_small_soapaction_returns_minus_one);
    RUN_TEST(test_build_exact_capacity_boundaries);
    RUN_TEST(test_object_id_per_list_kind);
    RUN_TEST(test_set_volume_builder);
    RUN_TEST(test_get_volume_builder);
    RUN_TEST(test_set_mute_builder);
    RUN_TEST(test_play_pause_next_previous_builders);
    RUN_TEST(test_set_av_transport_uri_builder);
    RUN_TEST(test_add_uri_to_queue_builder);
    RUN_TEST(test_remove_all_tracks_from_queue_builder);
    RUN_TEST(test_seek_track_builder);
    RUN_TEST(test_get_transport_info_and_position_info_builders);
    RUN_TEST(test_get_media_info_builder);
    RUN_TEST(test_get_zone_group_state_builder);
    RUN_TEST(test_browse_builder);
    RUN_TEST(test_get_mute_builder);
    RUN_TEST(test_become_coordinator_builder);
    return UNITY_END();
}
