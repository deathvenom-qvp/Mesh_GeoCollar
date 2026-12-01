# SPDX-License-Identifier: GPL-3.0-or-later

import time

import pytest
from fastapi.testclient import TestClient

from geocollar_base import phoneapi as papi
from geocollar_base import protocol
from geocollar_base.app import create_app

FENCE = {
    "type": "FeatureCollection",
    "features": [
        {
            "type": "Feature",
            "properties": {"kind": "keep_in", "danger_m": 0, "warning_m": 5, "attention_m": 5},
            "geometry": {
                "type": "Polygon",
                "coordinates": [[[-75.0, 40.0], [-74.998, 40.0], [-74.998, 40.002], [-75.0, 40.002], [-75.0, 40.0]]],
            },
        }
    ],
}


class FakeLink:
    """Stands in for the radio so the API can be tested without hardware."""

    def __init__(self):
        self.connected = True
        self.sent = []
        self.radio_keys = {}  # node ID -> public key the radio has
        self.asked = []  # NodeInfo requests
        self.contacts = []  # keys given to the radio

    def close(self):
        pass

    def radio_key(self, node_id):
        return self.radio_keys.get(node_id, "")

    def request_node_info(self, node_id):
        self.asked.append(node_id)

    def forget_key(self, node_id):
        self.radio_keys.pop(node_id, None)

    def ensure_contact(self, node_id):
        key = self.key_for(node_id)
        if key and self.radio_keys.get(node_id) != key:
            self.radio_keys[node_id] = key
            self.contacts.append((node_id, key))
            return True
        return False

    def forget_wifi(self, node_id, ssid, timeout=90):
        """self.wifi: node ID -> whether that collar holds the network; a collar not in it does
        not answer."""
        self.forgot = getattr(self, "forgot", []) + [(node_id, ssid)]
        if node_id not in getattr(self, "wifi", {}):
            raise TimeoutError("no reply")
        return self.wifi[node_id]

    def send_fences(self, node_id, zones, version, pulses=None):
        chunks = protocol.fence_chunks(zones, version, pulses)
        self.sent += [(node_id, c) for c in chunks]
        return len(chunks)

    def send_command(self, node_id, action, intensity=0, duration_ms=1000, seq=0):
        self.seqs = getattr(self, "seqs", []) + [seq]
        self.sent.append((node_id, protocol.encode_command(action, intensity, duration_ms)))

    # The sequence numbers on Config and Owner messages are kept apart from `sent` (they come
    # from the clock), in config_seqs and owner_seqs.
    def send_config(self, node_id, report_s, seq=0, anchor=None, gps_inside_s=None, gps_everywhere=False):
        self.gps_everywhere = getattr(self, "gps_everywhere", []) + [gps_everywhere]
        self.sent.append((node_id, protocol.encode_config(report_s)))
        self.config_seqs = getattr(self, "config_seqs", []) + [seq]
        self.anchors = getattr(self, "anchors", []) + [anchor]
        self.gps_inside = getattr(self, "gps_inside", []) + [gps_inside_s]

    def send_app_keys(self, node_id, keys, seq):
        self.sent.append((node_id, protocol.encode_app_keys(keys, seq)))
        self.app_keys = getattr(self, "app_keys", []) + [(node_id, list(keys), seq)]

    def send_owner(self, node_id, dog, owner, phone, seq=0):
        self.sent.append((node_id, protocol.encode_owner(dog, owner, phone)))
        self.owner_seqs = getattr(self, "owner_seqs", []) + [seq]
        self.key_at_send = getattr(self, "key_at_send", []) + [node_id in self.radio_keys]


def make(tmp_path):
    link = FakeLink()
    return TestClient(create_app({"data_dir": str(tmp_path)}, link=link)), link


def test_collar_fence_and_command_flow(tmp_path):
    client, link = make(tmp_path)
    assert client.post("/api/collars", json={"node_id": "!a1b2c3d4", "name": "Rex"}).status_code == 200
    assert link.sent.pop() == ("!a1b2c3d4", protocol.encode_owner("Rex", "", ""))

    r = client.put("/api/collars/!a1b2c3d4/fences", json=FENCE)
    assert r.status_code == 200 and r.json() == {"fence_version": 1, "chunks_sent": 1}
    assert link.sent[0][1][:2] == b"\x02\x01"

    r = client.put("/api/collars/!a1b2c3d4/fences", json=FENCE)
    assert r.json()["fence_version"] == 2

    r = client.post("/api/collars/!a1b2c3d4/command", json={"action": "vibrate", "intensity": 40, "duration_ms": 1500})
    assert r.status_code == 200
    assert link.sent[-1][0] == "!a1b2c3d4" and link.sent[-1][1][:6] == bytes.fromhex("02040228dc05")

    assert client.post("/api/collars/!a1b2c3d4/command", json={"action": "explode"}).status_code == 400
    assert client.put("/api/collars/!nope/fences", json=FENCE).status_code == 404
    assert client.put("/api/collars/!a1b2c3d4/fences", json={"type": "Point"}).status_code == 400


def test_status_is_recorded(tmp_path):
    client, _ = make(tmp_path)
    client.post("/api/collars", json={"node_id": "!a1b2c3d4", "name": "Rex"})
    client.app.state.store.record_status("!a1b2c3d4", {"state": "LOST", "lat": 40.001, "lon": -75.001})
    collars = client.get("/api/collars").json()
    assert collars["!a1b2c3d4"]["status"]["state"] == "LOST"
    assert collars["!a1b2c3d4"]["track"][0][1:] == [40.001, -75.001]


def test_index_served(tmp_path):
    client, _ = make(tmp_path)
    r = client.get("/")
    assert r.status_code == 200 and "Meshtastic" in r.text and "OpenShock" in r.text


def test_vendored_map_libraries_served(tmp_path):
    client, _ = make(tmp_path)
    page = client.get("/").text
    for path in ("static/vendor/leaflet/leaflet.js", "static/vendor/geoman/leaflet-geoman.min.js"):
        assert path in page
        assert client.get("/" + path).status_code == 200


def test_fence_properties_validated(tmp_path):
    client, link = make(tmp_path)
    client.post("/api/collars", json={"node_id": "!a1b2c3d4"})

    def with_props(**props):
        f = {**FENCE["features"][0], "properties": {**FENCE["features"][0]["properties"], **props}}
        return {"type": "FeatureCollection", "features": [f]}

    # Extra properties such as the page's zone name are kept but not sent.
    r = client.put("/api/collars/!a1b2c3d4/fences", json=with_props(name="Yard"))
    assert r.status_code == 200
    assert client.get("/api/collars").json()["!a1b2c3d4"]["fences"]["features"][0]["properties"]["name"] == "Yard"

    for bad in ({"kind": "keep_near"}, {"danger_m": -1}, {"warning_m": 300}, {"attention_m": None}):
        assert client.put("/api/collars/!a1b2c3d4/fences", json=with_props(**bad)).status_code == 400, bad

    # An empty set clears the collar's fences.
    r = client.put("/api/collars/!a1b2c3d4/fences", json={"type": "FeatureCollection", "features": []})
    assert r.status_code == 200 and link.sent[-1][1][6:] == b"\x00\x00\x00"


def test_parcels_round_trip(tmp_path):
    from fastapi.testclient import TestClient

    from geocollar_base.app import create_app

    class NoLink:
        connected = False
        last_error = ""

        def start(self):
            pass

        def close(self):
            pass

    c = TestClient(create_app({"data_dir": str(tmp_path)}, link=NoLink()))
    assert c.get("/api/parcels").json()["features"] == []
    square = [[-75, 40], [-75, 40.001], [-74.999, 40.001], [-74.999, 40], [-75, 40]]
    fc = {"type": "FeatureCollection", "features": [
        {"type": "Feature", "properties": {"PIN": "12-34", "nested": {"x": 1}, "AREA": 1.5},
         "geometry": {"type": "Polygon", "coordinates": [square]}},
        {"type": "Feature", "properties": {}, "geometry": {"type": "Point", "coordinates": [-75, 40]}},
        {"type": "Feature", "properties": {}, "geometry": {"type": "MultiPolygon", "coordinates": [[square], [square]]}},
    ]}
    assert c.put("/api/parcels", json=fc).json() == {"count": 2}
    got = c.get("/api/parcels").json()["features"]
    assert got[0]["properties"] == {"PIN": "12-34", "AREA": 1.5}
    assert got[1]["geometry"]["type"] == "MultiPolygon"
    projected = {"type": "FeatureCollection", "features": [{"type": "Feature", "properties": {},
        "geometry": {"type": "Polygon", "coordinates": [[[500000, 4400000], [500010, 4400000], [500010, 4400010], [500000, 4400000]]]}}]}
    assert "longitude/latitude" in c.put("/api/parcels", json=projected).json()["detail"]
    assert c.put("/api/parcels", json={"type": "FeatureCollection", "features": []}).json() == {"count": 0}
    assert c.get("/api/parcels").json()["features"] == []


def test_dog_name_and_contact_reach_the_collar(tmp_path):
    client, link = make(tmp_path)
    client.post("/api/collars", json={"node_id": "!a1b2c3d4"})
    assert link.sent[-1] == ("!a1b2c3d4", protocol.encode_owner("", "", ""))  # unnamed: collar says "Dog"

    r = client.put("/api/contact", json={"name": "Ken", "phone": "555-123-4567"})
    assert r.status_code == 200 and r.json()["sent_to"] == ["!a1b2c3d4"]
    assert client.get("/api/contact").json() == {"name": "Ken", "phone": "555-123-4567"}

    r = client.patch("/api/collars/!a1b2c3d4", json={"name": "  Rex  "})
    assert r.status_code == 200 and r.json()["name"] == "Rex"
    assert link.sent[-1] == ("!a1b2c3d4", bytes.fromhex("020503526578034b656e0c3535352d3132332d34353637"))

    assert client.patch("/api/collars/!a1b2c3d4", json={"name": "x" * 25}).status_code == 400
    assert client.patch("/api/collars/!a1b2c3d4", json={"name": " "}).status_code == 400
    assert client.patch("/api/collars/!nope", json={"name": "Rex"}).status_code == 404
    assert client.put("/api/contact", json={"name": "Ken", "phone": "call me"}).status_code == 400
    assert client.put("/api/contact", json={"name": "Ken", "phone": "1" * 21}).status_code == 400

    r = client.post("/api/collars/!a1b2c3d4/command", json={"action": "silence_lost"})
    assert r.status_code == 200 and link.sent[-1][1] == protocol.encode_command(protocol.CommandAction.SILENCE_LOST)


def test_collar_missing_owner_info_gets_it_on_next_report(tmp_path):
    link = FakeLink()
    link.connected = False
    client = TestClient(create_app({"data_dir": str(tmp_path)}, link=link))
    client.post("/api/collars", json={"node_id": "!a1b2c3d4", "name": "Rex"})
    assert link.sent == []
    link.connected = True
    # The link hands reports to the app; this is what MeshLink calls.
    status = {"state": "INSIDE", "lat": 40.0, "lon": -75.0, "beacon_active": False, "pki": True, "sender_key": "a2V5"}
    client.app.state.on_status("!a1b2c3d4", status)
    # With the settings: the default GPS interval inside the fences, 3 s.
    assert link.sent == [("!a1b2c3d4", protocol.encode_owner("Rex", "", "")), ("!a1b2c3d4", protocol.encode_config(0))]
    assert link.gps_inside == [protocol.DEFAULT_GPS_INSIDE_S]
    client.app.state.on_status("!a1b2c3d4", status)
    assert len(link.sent) == 2  # only once


def test_shock_switch_needs_confirmation(tmp_path):
    client, link = make(tmp_path)
    client.post("/api/collars", json={"node_id": "!a1b2c3d4", "name": "Rex"})
    url = "/api/collars/!a1b2c3d4/command"
    assert client.post(url, json={"action": "shock_on", "intensity": 10}).status_code == 400  # not confirmed
    assert client.post(url, json={"action": "shock_on", "intensity": 31, "confirm": True}).status_code == 400
    assert client.post(url, json={"action": "shock_on", "intensity": 0, "confirm": True}).status_code == 400
    assert client.post(url, json={"action": "shock_on", "intensity": 12, "confirm": True}).status_code == 200
    assert link.sent[-1][1] == protocol.encode_command(protocol.CommandAction.SHOCK_ON, 12)
    assert link.sent[-1][1][:6].hex() == "0204100ce803"
    assert client.get("/api/collars").json()["!a1b2c3d4"]["shock_level"] == 12
    assert client.post(url, json={"action": "shock_off"}).status_code == 200
    assert link.sent[-1][1] == protocol.encode_command(protocol.CommandAction.SHOCK_OFF)
    # A single shock (API only) is held to the same levels. The collar refuses it outside the bands.
    for level in (0, protocol.MAX_SHOCK_LEVEL + 1, 99):
        assert client.post(url, json={"action": "shock", "intensity": level}).status_code == 400, level
    # Only to a dog the collar last said is inside or in the warning band: the base does not pass
    # one on to a dog past the line or lost (collar firmware before 0.20 would play it).
    sent = len(link.sent)
    for state in (None, "OUTSIDE", "LOST", "NO_FENCE"):
        if state:
            client.app.state.on_status("!a1b2c3d4", {**GOOD, "state": state})
            sent = len(link.sent)
        assert client.post(url, json={"action": "shock", "intensity": 5}).status_code == 409, state
        assert len(link.sent) == sent
    for state in ("INSIDE", "WARNING"):
        client.app.state.on_status("!a1b2c3d4", {**GOOD, "state": state})
        assert client.post(url, json={"action": "shock", "intensity": 5}).status_code == 200
        assert link.sent[-1][1] == protocol.encode_command(protocol.CommandAction.SHOCK, 5)


def test_simulated_shock_switch(tmp_path):
    client, _ = make(tmp_path)
    node = client.post("/api/sim", json={"lat": 40, "lon": -75}).json()["node_id"]
    url = f"/api/collars/{node}/command"
    client.post(url, json={"action": "shock_on", "intensity": 8, "confirm": True})
    c = client.get("/api/collars").json()[node]
    assert c["status"]["shock_enabled"] and c["sim"]["shock_level"] == 8
    client.post(url, json={"action": "shock_off"})
    assert not client.get("/api/collars").json()[node]["status"]["shock_enabled"]


def test_reports_must_come_from_the_collar(tmp_path):
    client, link = make(tmp_path)
    on_status = client.app.state.on_status
    good = {"state": "INSIDE", "lat": 40.0, "lon": -75.0, "fence_version": 0, "pki": True, "sender_key": "S0VZMQ=="}
    on_status("!99999999", good)  # not a collar on this base: dropped, not added
    assert "!99999999" not in client.get("/api/collars").json()

    client.post("/api/collars", json={"node_id": "!a1b2c3d4", "name": "Rex"})
    on_status("!a1b2c3d4", {**good, "pki": False, "state": "LOST"})  # channel-encrypted: anyone could send it
    assert client.get("/api/collars").json()["!a1b2c3d4"]["status"] is None
    on_status("!a1b2c3d4", good)  # first real report: key remembered
    c = client.get("/api/collars").json()["!a1b2c3d4"]
    assert c["status"]["state"] == "INSIDE" and c["public_key"] == "S0VZMQ==" and "pki" not in c["status"]
    on_status("!a1b2c3d4", {**good, "sender_key": "T1RIRVI=", "state": "LOST"})  # another node using its ID
    c = client.get("/api/collars").json()["!a1b2c3d4"]
    assert c["status"]["state"] == "INSIDE" and c.get("key_mismatch")


def test_commands_carry_growing_sequence_numbers(tmp_path):
    client, link = make(tmp_path)
    client.post("/api/collars", json={"node_id": "!a1b2c3d4", "name": "Rex"})
    for _ in range(3):
        client.post("/api/collars/!a1b2c3d4/command", json={"action": "beep"})
    assert link.seqs[0] > 1_700_000_000 and link.seqs == sorted(set(link.seqs))


def test_new_fence_version_catches_up_with_the_collar(tmp_path):
    client, _ = make(tmp_path)
    client.post("/api/collars", json={"node_id": "!a1b2c3d4", "name": "Rex"})
    client.app.state.on_status("!a1b2c3d4", {"state": "INSIDE", "fence_version": 41, "pki": True, "sender_key": "S0VZ"})
    assert client.put("/api/collars/!a1b2c3d4/fences", json=FENCE).json()["fence_version"] == 42


def test_a_known_collar_saying_hello_gets_an_answer(tmp_path):
    # A collar reports only to a base that has talked to it. If the base's first message was lost
    # (say, while the collar restarted after setup), its hello is the cue to talk to it again.
    client, link = make(tmp_path)
    client.post("/api/collars", json={"node_id": "!a1b2c3d4", "name": "Rex"})
    link.sent.clear()
    on_hello = client.app.state.on_hello
    on_hello("!a1b2c3d4", {"has_admin_key": True, "has_fences": False, "battery_pct": 80, "long_name": "Rex"})
    assert link.sent == [("!a1b2c3d4", protocol.encode_owner("Rex", "", ""))]
    assert client.get("/api/collars").json()["!a1b2c3d4"]["hello"]["battery_pct"] == 80
    on_hello("!a1b2c3d4", {"has_admin_key": True})  # again within 30 s: ignored
    assert len(link.sent) == 1
    assert client.get("/api/discovered").json() == {}  # known collars are not "new"

    # Its first report clears the hello.
    client.app.state.on_status("!a1b2c3d4", {"state": "NO_FENCE", "lat": 0, "lon": 0, "pki": True, "sender_key": "a2V5"})
    assert "hello" not in client.get("/api/collars").json()["!a1b2c3d4"]


def test_a_collar_whose_key_the_radio_lacks_is_asked_for_it(tmp_path):
    # Set up by hand (or before the base kept the key from setup): the radio can't encrypt to it.
    client, link = make(tmp_path)
    client.post("/api/collars", json={"node_id": "!a1b2c3d4", "name": "Rex"})
    st = client.app.state
    st.on_hello("!a1b2c3d4", {"has_admin_key": True})
    assert link.asked == ["!a1b2c3d4"]
    st.on_send_error("!a1b2c3d4", "PKI_SEND_FAIL_PUBLIC_KEY")
    c = client.get("/api/collars").json()["!a1b2c3d4"]
    assert c["send_error"]["reason"] == "PKI_SEND_FAIL_PUBLIC_KEY" and link.asked == ["!a1b2c3d4"]  # 10 min apart
    # Once the radio has its key, the hello needs no NodeInfo swap; a report clears the error.
    link.radio_keys["!a1b2c3d4"] = "a2V5"
    st.on_status("!a1b2c3d4", {"state": "NO_FENCE", "lat": 0, "lon": 0, "pki": True, "sender_key": "a2V5"})
    assert "send_error" not in client.get("/api/collars").json()["!a1b2c3d4"]


def test_name_and_settings_go_again_after_a_failed_send(tmp_path, monkeypatch):
    # The radio says a message to the collar failed (out of range, say), but not which one.
    client, link = make(tmp_path)
    client.post("/api/collars", json={"node_id": "!a1b2c3d4", "name": "Rex"})
    now = [time.time()]
    monkeypatch.setattr(time, "time", lambda: now[0])
    st = client.app.state
    st.on_status("!a1b2c3d4", GOOD)
    link.sent.clear()
    st.on_status("!a1b2c3d4", GOOD)
    assert link.sent == []  # both arrived, as far as the base knows
    st.on_send_error("!a1b2c3d4", "MAX_RETRANSMIT")
    st.on_status("!a1b2c3d4", GOOD)
    both = [("!a1b2c3d4", protocol.encode_owner("Rex", "", "")), ("!a1b2c3d4", protocol.encode_config(0))]
    assert link.sent == both

    # A lost collar out of reach: it reports every 30 s, and every send to it fails. The two go
    # again 1, 2, 4... minutes apart, not after every report.
    tries = []
    for _ in range(30):  # 15 minutes
        link.sent.clear()
        st.on_send_error("!a1b2c3d4", "MAX_RETRANSMIT")
        now[0] += 30
        st.on_status("!a1b2c3d4", {**GOOD, "state": "LOST"})
        if link.sent:
            assert link.sent == both
            tries.append(now[0])
    assert [round(b - a) for a, b in zip(tries, tries[1:])] == [120, 240, 480]
    # Through again: once a report finds nothing to send, the next failure is answered at once.
    link.sent.clear()
    now[0] += 3600
    st.on_status("!a1b2c3d4", GOOD)
    assert link.sent == [] and "resend" not in client.get("/api/collars").json()["!a1b2c3d4"]
    st.on_send_error("!a1b2c3d4", "MAX_RETRANSMIT")
    st.on_status("!a1b2c3d4", GOOD)
    assert link.sent == both


def test_the_owner_is_told_once_when_a_dog_is_lost(tmp_path, monkeypatch):
    from geocollar_base import firmware as fw

    told = []
    monkeypatch.setattr(fw, "notify_home_assistant", lambda title, message, nid: told.append((title, nid)) or True)
    client, _ = make(tmp_path)
    client.post("/api/collars", json={"node_id": "!a1b2c3d4", "name": "Rex"})
    on_status = client.app.state.on_status
    on_status("!a1b2c3d4", {**GOOD, "state": "OUTSIDE"})
    assert told == []
    lost = {**GOOD, "state": "LOST", "msg_type": "BREACH"}
    on_status("!a1b2c3d4", lost)
    on_status("!a1b2c3d4", lost)  # a lost collar repeats it every 30 s
    assert told == [("GeoCollar: Rex is lost", "geocollar_lost_a1b2c3d4")]
    entries = client.get("/api/collars/!a1b2c3d4/log").json()["entries"]
    assert entries[-2]["alerted"] is True and "alerted" not in entries[-1]
    # Home, then lost again: told again. Outside Home Assistant nothing can show it, and the log says so, once.
    on_status("!a1b2c3d4", GOOD)
    monkeypatch.setattr(fw, "notify_home_assistant", lambda *a: False)
    on_status("!a1b2c3d4", lost)
    on_status("!a1b2c3d4", lost)
    entries = client.get("/api/collars/!a1b2c3d4/log").json()["entries"]
    assert entries[-2]["alerted"] is False and "alerted" not in entries[-1]
    # In Home Assistant an alert that did not get through (Home Assistant restarting) goes with the next report.
    monkeypatch.setenv("SUPERVISOR_TOKEN", "t")
    on_status("!a1b2c3d4", GOOD)
    answers = [False, True]
    monkeypatch.setattr(fw, "notify_home_assistant", lambda *a: told.append(a[2]) or answers.pop(0))
    told.clear()
    for _ in range(3):
        on_status("!a1b2c3d4", lost)
    assert told == ["geocollar_lost_a1b2c3d4"] * 2
    assert [e.get("alerted") for e in client.get("/api/collars/!a1b2c3d4/log").json()["entries"][-3:]] == [False, True, None]


def test_phones_find_a_collar_by_the_short_name_the_radio_heard(tmp_path):
    client, link = make(tmp_path)
    client.post("/api/collars", json={"node_id": "!a1b2c3d4", "name": "Rex"})
    client.post("/api/collars", json={"node_id": "!0badf00d"})
    # Unnamed, Meshtastic 2.8 calls it after the end of its MAC address ("Meshtastic_1a2b"). Rex is
    # named after the dog, which the radio has not heard yet.
    names = {"!0badf00d": "1a2b"}
    link.short_name = lambda node_id: names.get(node_id, "")
    code, _ = enrolled(client, client.post("/api/phones", json={}).json()["code"])
    assert {c["node_id"]: c["ble_name"] for c in code["collars"]} == {"!0badf00d": "1a2b", "!a1b2c3d4": "REX"}


def test_setup_gives_the_radio_the_collars_key(tmp_path, monkeypatch):
    # "Set up only" on a collar that is already locked to this base still teaches the base its key.
    from geocollar_base import firmware as fw

    client, link = make(tmp_path)
    client.post("/api/collars", json={"node_id": "!a1b2c3d4", "name": "Rex"})
    monkeypatch.setattr(fw, "serial_ports", lambda: [{"device": "/dev/ttyACM0"}])
    monkeypatch.setattr(fw, "setup_collar", lambda job, port, base, name="", **kw: {
        "node_id": "!a1b2c3d4", "already_locked": True, "public_key": "S0VZMQ=="})
    job = client.post("/api/firmware/setup-usb", json={"port": "/dev/ttyACM0"})
    assert job.status_code == 200
    for _ in range(100):
        if client.get(f"/api/firmware/jobs/{job.json()['id']}").json()["state"] != "running":
            break
        time.sleep(0.05)
    c = client.get("/api/collars").json()["!a1b2c3d4"]
    assert c["public_key"] == "S0VZMQ==" and c["locked"] and link.contacts == [("!a1b2c3d4", "S0VZMQ==")]
    assert link.key_at_send[-1]  # and then the base talks to it, so it starts reporting
    # Reports must now carry that key.
    client.app.state.on_status("!a1b2c3d4", {"state": "LOST", "pki": True, "sender_key": "T1RIRVI="})
    assert client.get("/api/collars").json()["!a1b2c3d4"].get("key_mismatch")

    # A collar the base didn't have yet: added, its key given to the radio, and only then written to.
    monkeypatch.setattr(fw, "setup_collar", lambda job, port, base, name="", **kw: {
        "node_id": "!0000beef", "already_locked": True, "public_key": "QkVFRg=="})
    job = client.post("/api/firmware/setup-usb", json={"port": "/dev/ttyACM0", "name": "Biscuit"}).json()
    for _ in range(100):
        if client.get(f"/api/firmware/jobs/{job['id']}").json()["state"] != "running":
            break
        time.sleep(0.05)
    assert client.get("/api/collars").json()["!0000beef"]["name"] == "Biscuit"
    assert link.sent[-1][0] == "!0000beef" and link.key_at_send[-1]

    # Meshtastic 2.7 says PKI_FAILED when its radio has no key for the collar: give it again, ask.
    client.app.state.on_send_error("!0000beef", "PKI_FAILED")
    assert "!0000beef" not in link.radio_keys and link.asked == ["!0000beef"]


def test_rename_and_report_interval(tmp_path):
    client, link = make(tmp_path)
    client.post("/api/collars", json={"node_id": "!a1b2c3d4", "name": "Rex"})
    link.sent.clear()
    r = client.patch("/api/collars/!a1b2c3d4", json={"name": "Biscuit", "report_s": 300}).json()
    assert r["name"] == "Biscuit" and r["report_s"] == 300 and r["owner_sent"] and r["config_sent"]
    assert link.sent == [("!a1b2c3d4", protocol.encode_owner("Biscuit", "", "")),
                         ("!a1b2c3d4", protocol.encode_config(300))]
    # Same interval again: only the name goes.
    link.sent.clear()
    client.patch("/api/collars/!a1b2c3d4", json={"name": "Biscuit", "report_s": 300})
    assert link.sent == [("!a1b2c3d4", protocol.encode_owner("Biscuit", "", ""))]
    for bad in (10, 7200):
        assert client.patch("/api/collars/!a1b2c3d4", json={"report_s": bad}).status_code == 400

    # The GPS interval inside the fences: 3 s until the owner picks another, 0 (always on) to 30.
    assert client.get("/api/collars").json()["!a1b2c3d4"]["gps_inside_s"] == 3
    for bad in (-1, 31):
        assert client.patch("/api/collars/!a1b2c3d4", json={"gps_inside_s": bad}).status_code == 400
    link.sent.clear()
    r = client.patch("/api/collars/!a1b2c3d4", json={"gps_inside_s": 0}).json()
    assert r["gps_inside_s"] == 0 and r["config_sent"] and link.gps_inside[-1] == 0
    assert link.sent == [("!a1b2c3d4", protocol.encode_config(300))]
    link.sent.clear()
    client.patch("/api/collars/!a1b2c3d4", json={"gps_inside_s": 0})  # the same again: nothing goes
    assert link.sent == []
    # The override: that interval wherever the dog is inside.
    assert client.get("/api/collars").json()["!a1b2c3d4"]["gps_everywhere"] is False
    r = client.patch("/api/collars/!a1b2c3d4", json={"gps_everywhere": True}).json()
    assert r["gps_everywhere"] is True and r["config_sent"] and link.gps_everywhere[-1] is True
    r = client.patch("/api/collars/!a1b2c3d4", json={"gps_everywhere": False}).json()
    assert r["gps_everywhere"] is False and link.gps_everywhere[-1] is False
    assert client.patch("/api/collars/!a1b2c3d4", json={"name": " "}).status_code == 400

    # Not sent while the radio is away: it goes with the collar's next report.
    link.connected = False
    r = client.patch("/api/collars/!a1b2c3d4", json={"report_s": 60}).json()
    assert r["config_sent"] is False and r["report_s"] == 60
    link.connected = True
    link.sent.clear()
    client.app.state.on_status("!a1b2c3d4", {"state": "INSIDE", "pki": True, "sender_key": "a2V5"})
    assert ("!a1b2c3d4", protocol.encode_config(60)) in link.sent
    assert client.get("/api/collars").json()["!a1b2c3d4"]["config_sent"] == [60, 0, "", -75, 0, False]


def test_a_collar_that_does_not_trust_the_base_is_not_sent_anything(tmp_path):
    client, link = make(tmp_path)
    client.post("/api/collars", json={"node_id": "!a1b2c3d4", "name": "Rex"})
    link.sent.clear()
    client.app.state.on_hello("!a1b2c3d4", {"has_admin_key": False})
    assert link.sent == []
    assert client.get("/api/collars").json()["!a1b2c3d4"]["hello"]["has_admin_key"] is False


GOOD = {"state": "INSIDE", "lat": 40.0, "lon": -75.0, "pki": True, "sender_key": "a2V5"}


def test_owner_and_config_are_numbered_for_firmware_that_reads_numbers(tmp_path):
    client, link = make(tmp_path)
    client.post("/api/collars", json={"node_id": "!a1b2c3d4", "name": "Rex"})
    assert link.owner_seqs == [0]  # nothing heard from the collar yet: the form every firmware reads

    # Firmware before 0.16 (no "numbered" flag in its reports) keeps getting the plain form.
    client.app.state.on_status("!a1b2c3d4", GOOD)
    client.patch("/api/collars/!a1b2c3d4", json={"name": "Biscuit"})
    assert link.owner_seqs == [0, 0]
    # The settings are always numbered: older firmware skips the number. The first report brought
    # the default GPS interval inside the fences; the new report interval goes again.
    client.patch("/api/collars/!a1b2c3d4", json={"report_s": 300})
    assert len(link.config_seqs) == 2 and all(s > 1_700_000_000 for s in link.config_seqs)

    # The collar is updated and says it reads numbers: the name goes again, numbered this time, so
    # the collar stops accepting an unnumbered (replayable) one. The interval already had a number.
    link.sent.clear()
    client.app.state.on_status("!a1b2c3d4", {**GOOD, "numbered": True})
    assert link.sent == [("!a1b2c3d4", protocol.encode_owner("Biscuit", "", ""))]
    assert link.owner_seqs[-1] > link.config_seqs[0]
    # Nothing more on later reports, and every later message carries a larger number.
    link.sent.clear()
    client.app.state.on_status("!a1b2c3d4", {**GOOD, "numbered": True})
    assert link.sent == []
    client.patch("/api/collars/!a1b2c3d4", json={"name": "Rex", "report_s": 60})
    assert link.owner_seqs[-1] > link.owner_seqs[-2] and link.config_seqs[-1] > link.owner_seqs[-1]
    c = client.get("/api/collars").json()["!a1b2c3d4"]
    assert c["numbered"] is True and c["owner_seq"] == link.owner_seqs[-1] and c["config_seq"] == link.config_seqs[-1]

    # Back on old firmware: plain again.
    client.app.state.on_status("!a1b2c3d4", GOOD)
    client.patch("/api/collars/!a1b2c3d4", json={"name": "Max"})
    assert link.owner_seqs[-1] == 0


def test_a_page_on_another_site_cannot_change_anything(tmp_path):
    client, link = make(tmp_path)
    client.post("/api/collars", json={"node_id": "!a1b2c3d4", "name": "Rex"})
    link.sent.clear()
    url, beep = "/api/collars/!a1b2c3d4/command", {"action": "beep"}

    # A browser names the page a request comes from. Another site: refused, whatever the method.
    for origin in ("https://evil.example", "http://evil.example:8099", "null"):
        r = client.post(url, json=beep, headers={"Origin": origin})
        assert r.status_code == 403 and "another website" in r.json()["detail"]
    # Also in the form a page can send without the browser asking first (no JSON content type).
    r = client.post(url, content=b'{"action":"beep"}', headers={"Origin": "https://evil.example", "Content-Type": "text/plain"})
    assert r.status_code == 403
    assert client.delete("/api/collars/!a1b2c3d4", headers={"Origin": "https://evil.example"}).status_code == 403
    assert client.put("/api/contact", json={"name": "x", "phone": ""}, headers={"Origin": "https://evil.example"}).status_code == 403
    assert link.sent == [] and "!a1b2c3d4" in client.get("/api/collars").json()

    # The app's own page (the Origin is the address it was reached on), a proxy in front of it that
    # says which address that was, Home Assistant's ingress, and anything that is not a browser.
    assert client.post(url, json=beep, headers={"Origin": "http://testserver"}).status_code == 200
    assert client.post(url, json=beep, headers={"Origin": "https://dogs.example", "X-Forwarded-Host": "dogs.example"}).status_code == 200
    assert client.post(url, json=beep, headers={"Origin": "https://ha.example:8123", "X-Ingress-Path": "/api/hassio_ingress/abc"}).status_code == 200
    assert client.post(url, json=beep).status_code == 200
    assert len(link.sent) == 4
    # Reading is not restricted: the browser already keeps another site from seeing the answer.
    assert client.get("/api/collars", headers={"Origin": "https://evil.example"}).status_code == 200


def test_bad_input_is_refused_not_stored(tmp_path):
    client, link = make(tmp_path)
    for bad in ("<img src=x onerror=alert(1)>", "a1b2c3d4", "!a1b2c3d", "!a1b2c3d4e", "!g1b2c3d4", ""):
        assert client.post("/api/collars", json={"node_id": bad, "name": "Rex"}).status_code == 400
    assert client.post("/api/collars", json={"node_id": "!a1b2c3d4", "name": "x" * 25}).status_code == 400
    assert client.get("/api/collars").json() == {}
    # Upper case and stray spaces are tidied, as is the name.
    r = client.post("/api/collars", json={"node_id": " !A1B2C3D4 ", "name": "  Rex \n the  dog "})
    assert r.status_code == 200 and list(client.get("/api/collars").json()) == ["!a1b2c3d4"]
    assert client.get("/api/collars").json()["!a1b2c3d4"]["name"] == "Rex the dog"
    assert client.post("/api/sim", json={"name": "x" * 25, "lat": 40, "lon": -75}).status_code == 400

    link.sent.clear()
    url = "/api/collars/!a1b2c3d4/command"
    for body in ({"action": "vibrate", "intensity": 100}, {"action": "vibrate", "intensity": -1},
                 {"action": "beep", "duration_ms": 0}, {"action": "beep", "duration_ms": 3001},
                 {"action": "beep", "duration_ms": 70000}, {"action": "nope"}):
        assert client.post(url, json=body).status_code == 400, body
    assert link.sent == []
    assert client.post(url, json={"action": "vibrate", "intensity": 99, "duration_ms": 3000}).status_code == 200

    # Fences that are not the GeoJSON the page sends: a 400 that says so, never a crash.
    ring = [[-75.0, 40.0], [-74.998, 40.0], [-74.998, 40.002], [-75.0, 40.002], [-75.0, 40.0]]
    poly = {"type": "Feature", "properties": {}, "geometry": {"type": "Polygon", "coordinates": [ring]}}
    for bad in ({"type": "FeatureCollection", "features": None},
                {"type": "FeatureCollection", "features": [None]},
                {"type": "FeatureCollection", "features": ["x"]},
                {"type": "FeatureCollection", "features": [{**poly, "geometry": {"type": "Polygon", "coordinates": []}}]},
                {"type": "FeatureCollection", "features": [{**poly, "geometry": {"type": "Polygon", "coordinates": [[1, 2, 3]]}}]},
                {"type": "FeatureCollection", "features": [{**poly, "geometry": {"type": "Polygon", "coordinates": [[["a", "b"]] * 4]}}]},
                {"type": "Feature"}):
        r = client.put("/api/collars/!a1b2c3d4/fences", json=bad)
        assert r.status_code == 400 and "invalid fences" in r.json()["detail"], bad
    assert client.get("/api/collars").json()["!a1b2c3d4"]["fences"] is None
    assert client.put("/api/collars/!a1b2c3d4/fences", json={"type": "FeatureCollection", "features": [poly]}).status_code == 200


def test_a_report_without_a_gps_fix_does_not_extend_the_trail(tmp_path):
    client, _ = make(tmp_path)
    client.post("/api/collars", json={"node_id": "!a1b2c3d4", "name": "Rex"})
    client.app.state.on_status("!a1b2c3d4", GOOD)
    client.app.state.on_status("!a1b2c3d4", {**GOOD, "no_fix": True})  # the same position, repeated
    c = client.get("/api/collars").json()["!a1b2c3d4"]
    assert len(c["track"]) == 1 and c["status"]["no_fix"] is True and c["status"]["lat"] == 40.0

    # The collar restarts indoors: no fix since boot, so it has no position to report. The base
    # keeps the last one it knew instead of taking the dog off the map.
    client.app.state.on_status("!a1b2c3d4", {**GOOD, "no_fix": True, "lat": 0.0, "lon": 0.0})
    c = client.get("/api/collars").json()["!a1b2c3d4"]
    assert c["status"]["lat"] == 40.0 and c["status"]["lon"] == GOOD["lon"] and len(c["track"]) == 1
    # A collar this base has never had a position from stays without one.
    client.post("/api/collars", json={"node_id": "!0000beef", "name": "Biscuit"})
    client.app.state.on_status("!0000beef", {**GOOD, "no_fix": True, "lat": 0.0, "lon": 0.0})
    b = client.get("/api/collars").json()["!0000beef"]
    assert b["status"]["lat"] == 0.0 and b["status"]["lon"] == 0.0 and not b.get("track")


def test_a_damaged_data_file_falls_back_to_the_backup(tmp_path, monkeypatch):
    from geocollar_base import store as store_mod

    s = store_mod.Store(tmp_path)
    s.upsert_collar("!a1b2c3d4", "Rex")
    monkeypatch.setattr(store_mod, "BACKUP_EVERY_S", 0)  # back up on the next save
    s.set_collar_info("!a1b2c3d4", "firmware", "0.16.0")  # the backup holds the file before this save
    assert (tmp_path / "geocollar.json.bak").exists()

    # A power cut left half a file: the backup is used and the damaged file kept for a look.
    (tmp_path / "geocollar.json").write_text('{"collars": {"!a1b2')
    again = store_mod.Store(tmp_path)
    assert again.collar("!a1b2c3d4")["name"] == "Rex"
    assert len(list(tmp_path.glob("geocollar.json.damaged-*"))) == 1
    again.upsert_collar("!0000beef", "Biscuit")  # and saving works again
    assert set(store_mod.Store(tmp_path).collars()) == {"!a1b2c3d4", "!0000beef"}

    # Valid JSON of the wrong shape, and no backup: a fresh start, not a crash.
    other = tmp_path / "other"
    other.mkdir()
    (other / "geocollar.json").write_text("[1, 2, 3]")
    assert store_mod.Store(other).collars() == {}
    # A collar saved by an old version without a trail still takes reports.
    (other / "geocollar.json").write_text('{"collars": {"!a1b2c3d4": {"name": "Rex"}}}')
    old = store_mod.Store(other)
    old.record_status("!a1b2c3d4", {"lat": 40.0, "lon": -75.0})
    assert len(old.collar("!a1b2c3d4")["track"]) == 1


def test_wifi_updates_are_gone_and_the_saved_network_is_forgotten(tmp_path, monkeypatch):
    from geocollar_base import store as store_mod

    def wait(client, job_id):
        for _ in range(200):
            j = client.get(f"/api/firmware/jobs/{job_id}").json()
            if j["state"] != "running":
                return j
            time.sleep(0.02)
        raise AssertionError("job did not finish")

    # An older version kept the home Wi-Fi name and password for Wi-Fi updates, and its hourly
    # backup has them too.
    monkeypatch.setattr(store_mod, "BACKUP_EVERY_S", 0)
    old = store_mod.Store(tmp_path)
    old.upsert_collar("!a1b2c3d4", "Rex")
    old.upsert_collar("!0000beef", "Biscuit")
    old.set_setting("ota_wifi", {"ssid": "home", "psk": "hunter2-secret"})
    old.set_setting("home", [40.0, -75.0])
    assert "hunter2-secret" in (tmp_path / "geocollar.json.bak").read_text()
    monkeypatch.setattr(store_mod, "BACKUP_EVERY_S", 3600)

    client, link = make(tmp_path)
    # The password is gone from the data file and from its backup. Only the network's name is
    # kept, until the collars have been asked to forget it as well.
    files = list(tmp_path.glob("geocollar.json*"))
    assert len(files) >= 2
    for f in files:
        assert "hunter2-secret" not in f.read_text(), f
    assert client.get("/api/firmware").json()["wifi_leftover"] == "home"

    # The collars are asked over the mesh. Rex had the network; Biscuit does not answer.
    link.wifi = {"!a1b2c3d4": True}
    done = wait(client, client.post("/api/firmware/forget-wifi").json()["id"])
    assert done["state"] == "done" and "Removed from Rex" in done["step"] and "No answer from Biscuit" in done["step"]
    assert link.forgot == [("!a1b2c3d4", "home"), ("!0000beef", "home")]
    assert client.get("/api/firmware").json()["wifi_leftover"] == "home"  # Biscuit is still to do

    # A second run asks only Biscuit, which never had the network. Then nothing is left to do.
    link.wifi = {"!0000beef": False}
    link.forgot = []
    done = wait(client, client.post("/api/firmware/forget-wifi").json()["id"])
    assert done["state"] == "done" and "No collar had it" in done["step"]
    assert link.forgot == [("!0000beef", "home")]
    assert client.get("/api/firmware").json()["wifi_leftover"] is None
    assert client.post("/api/firmware/forget-wifi").status_code == 409

    # A base that never saved a network has nothing to offer.
    other, _ = make(tmp_path / "fresh")
    other.post("/api/collars", json={"node_id": "!a1b2c3d4", "name": "Rex"})
    assert other.get("/api/firmware").json()["wifi_leftover"] is None
    assert other.post("/api/firmware/forget-wifi").status_code == 409


def test_collar_log_and_clearing_the_path(tmp_path):
    client, link = make(tmp_path)
    app = client.app
    for node_id, name in (("!a1b2c3d4", "Rex"), ("!0000beef", "Biscuit")):
        client.post("/api/collars", json={"node_id": node_id, "name": name})
    assert client.get("/api/collars/!a1b2c3d4/log").json() == {"total": 0, "entries": []}

    def report(node_id, **over):
        status = {"state": "INSIDE", "fence_version": 0, "battery_pct": 88, "lat": 40.001, "lon": -75.001, "pdop": 1.2,
                  "sats": 14, "clearance_m": 14, "no_fix": False, "pki": True, "sender_key": "a2V5" + node_id[1:3]}
        app.state.on_status(node_id, {**status, **over})

    t0 = time.time()
    report("!a1b2c3d4")
    report("!a1b2c3d4", lat=40.002, lon=-75.002, state="WARNING", battery_pct=87)
    report("!a1b2c3d4", lat=0.0, lon=0.0, no_fix=True, sats=0, state="NO_FENCE")  # no fix: logged without a position
    report("!0000beef", lat=41.0, lon=-76.0)
    report("!deadbeef")  # not a collar on this base: nothing is kept
    log = client.get("/api/collars/!a1b2c3d4/log").json()
    assert log["total"] == 3 and [e.get("lat") for e in log["entries"]] == [40.001, 40.002, None]
    first, second, third = log["entries"]
    assert first == {"t": first["t"], "state": "INSIDE", "bat": 88, "sats": 14, "lat": 40.001, "lon": -75.001}
    assert second["state"] == "WARNING" and second["bat"] == 87 and t0 - 1 <= first["t"] <= second["t"] <= time.time() + 1
    assert third == {"t": third["t"], "state": "NO_FENCE", "bat": 88, "sats": 0}
    assert client.get("/api/collars/!0000beef/log").json()["total"] == 1
    assert client.get("/api/collars/!deadbeef/log").status_code == 404
    assert not (tmp_path / "log" / "deadbeef.jsonl").exists() and (tmp_path / "log" / "a1b2c3d4.jsonl").exists()
    # From a time on, and only the newest when there are more than asked for.
    assert client.get(f"/api/collars/!a1b2c3d4/log?since={time.time() + 5}").json() == {"total": 0, "entries": []}
    newest = client.get("/api/collars/!a1b2c3d4/log?limit=2").json()
    assert newest["total"] == 3 and [e.get("lat") for e in newest["entries"]] == [40.002, None]
    # What is new since the page last asked: only the later entries, with the count of them all.
    fresh = client.get(f"/api/collars/!a1b2c3d4/log?after={second['t']}").json()
    assert fresh["total"] == 3 and fresh["entries"] == [e for e in log["entries"] if e["t"] > second["t"]]

    # Clearing the path on the map leaves the log, and the other collar, alone.
    assert len(client.get("/api/collars").json()["!a1b2c3d4"]["track"]) == 2
    assert client.delete("/api/collars/!a1b2c3d4/track").json() == {"cleared": "!a1b2c3d4"}
    collars = client.get("/api/collars").json()
    assert collars["!a1b2c3d4"]["track"] == [] and len(collars["!0000beef"]["track"]) == 1
    assert collars["!a1b2c3d4"]["status"]["lat"] == 40.002  # the collar's last known position stays
    assert client.get("/api/collars/!a1b2c3d4/log").json()["total"] == 3
    assert client.delete("/api/collars/!nope0000/track").status_code == 404
    report("!a1b2c3d4", lat=40.003, lon=-75.003)
    assert [p[1] for p in client.get("/api/collars").json()["!a1b2c3d4"]["track"]] == [40.003]  # and starts again

    # Clearing the log; removing a collar removes its log too.
    assert client.delete("/api/collars/!a1b2c3d4/log").json() == {"cleared": "!a1b2c3d4"}
    assert client.get("/api/collars/!a1b2c3d4/log").json()["total"] == 0
    assert len(client.get("/api/collars").json()["!a1b2c3d4"]["track"]) == 1
    client.delete("/api/collars/!0000beef")
    assert not (tmp_path / "log" / "0000beef.jsonl").exists()
    # Another site's page can't clear either (the same rule as every other change).
    assert client.delete("/api/collars/!a1b2c3d4/log", headers={"origin": "https://evil.example"}).status_code == 403


def test_collar_log_file(tmp_path):
    from geocollar_base.collarlog import CollarLog

    clog = CollarLog(tmp_path, keep=8)
    for i in range(10):
        clog.add("!a1b2c3d4", {"t": 1000 + i, "lat": 40.0 + i, "lon": -75.0})
    assert clog.read("!a1b2c3d4")["total"] == 10  # may grow a quarter past the limit...
    clog.add("!a1b2c3d4", {"t": 1010})
    got = clog.read("!a1b2c3d4")
    assert got["total"] == 8 and [e["t"] for e in got["entries"]] == list(range(1003, 1011))  # ...then the oldest go
    # It is read from the file, so it survives a restart, and a line cut short by a power cut is skipped.
    with open(tmp_path / "log" / "a1b2c3d4.jsonl", "a") as f:
        f.write('{"t": 1011, "lat": 4')
    again = CollarLog(tmp_path, keep=8)
    assert [e["t"] for e in again.read("!a1b2c3d4", since=1008)["entries"]] == [1008, 1009, 1010]
    again.add("!a1b2c3d4", {"t": 1012})
    assert again.read("!a1b2c3d4", since=1010)["total"] == 2
    # A collar that got a new node ID during setup keeps its log.
    again.move("!a1b2c3d4", "!0badf00d")
    assert again.read("!a1b2c3d4")["total"] == 0 and again.read("!0badf00d", since=1010)["total"] == 2
    again.move("!11111111", "!22222222")  # nothing to move
    again.clear("!0badf00d")
    again.clear("!0badf00d")
    assert again.read("!0badf00d") == {"total": 0, "entries": []}
    # A node ID becomes a file name: anything else is refused.
    for bad in ("../../etc/passwd", "!a1b2c3d", "a1b2c3d4", "!A1B2C3D4", ""):
        with pytest.raises(ValueError):
            clog.add(bad, {"t": 1})
        with pytest.raises(ValueError):
            clog.read(bad)


# -- The companion app -------------------------------------------------------------------------
def enrolled(client, code_text: str):
    """Scan a Connect app code as the app does. Returns what the phone got (its key for the
    collars and the collar list) and the phone, for the phone API."""
    phone = papi.TestPhone(client, code_text)
    r = phone.enroll()
    assert r.status_code == 200, r.text
    w = phone.welcome
    return {"home": w["home"], "key_id": w["ble_key_id"], "key": papi.b64d(w["ble_key"]), "collars": w["collars"]}, phone


def keys_for(code: dict, node_id: str) -> tuple[int, bytes]:
    """The key a collar gets for the phone that scanned `code`."""
    return code["key_id"], protocol.collar_app_key(code["key"], node_id)


def test_linking_a_phone_links_it_to_every_collar_on_the_base(tmp_path):
    client, link = make(tmp_path)
    assert client.post("/api/phones", json={}).status_code == 409  # no collars yet
    client.post("/api/collars", json={"node_id": "!a1b2c3d4", "name": "Rex"})
    client.post("/api/collars", json={"node_id": "!0badf00d", "name": "Bella"})
    client.app.state.store.set_collar_info("!a1b2c3d4", "ble_pin", 482913)
    assert client.get("/api/phones").json() == {
        "phones": [], "max": 4, "room": 4, "synced": {"!a1b2c3d4": True, "!0badf00d": True}}

    r = client.post("/api/phones", json={"name": "  Ken's   phone "})
    assert r.status_code == 200
    body = r.json()
    assert body["phone"]["name"] == "Ken's phone" and body["room"] == 3
    row = body["phones"][0]
    assert row == {**body["phone"], "created": row["created"], "missing": [], "api": False, "legacy": False,
                   "enrolled": None, "last_seen": None, "code_expires": row["code_expires"]}
    assert 590 < row["code_expires"] - time.time() <= 600 and body["expires"] == row["code_expires"]
    assert body["synced"] == {"!a1b2c3d4": False, "!0badf00d": False}
    # One QR code for the whole base. Nothing in it can be read: no name, address or key.
    assert not any(x in body["code"] for x in ("Rex", "Bella", "a1b2c3d4", "http", "geocollar", "482913"))
    # The phone scans it and gets its key, and how to find each collar, over the network.
    code, _ = enrolled(client, body["code"])
    assert code["home"] and f"{code['key_id']:08x}" == body["phone"]["id"] and len(code["key"]) == 16
    assert code["collars"] == [
        {"node_id": "!0badf00d", "pin": None, "ble_name": "BELL", "dog": "Bella", "sim": False},
        {"node_id": "!a1b2c3d4", "pin": 482913, "ble_name": "REX", "dog": "Rex", "sim": False}]
    # Each collar gets a key of its own, made from the phone's.
    sent = {node: (keys, seq) for node, keys, seq in link.app_keys}
    assert sent["!a1b2c3d4"][0] == [keys_for(code, "!a1b2c3d4")]
    assert sent["!0badf00d"][0] == [keys_for(code, "!0badf00d")]
    assert keys_for(code, "!a1b2c3d4") != keys_for(code, "!0badf00d")

    # The key is given out that once: nothing the page can ask for carries it afterwards.
    b64 = papi.b64e(code["key"])
    assert b64 not in body["code"]
    secrets_ = [code["key"].hex(), b64] + [keys_for(code, n)[1].hex() for n in sent]
    for path in ("/api/collars", "/api/phones", "/api/collars/!a1b2c3d4/apps"):
        text = client.get(path).text
        assert not any(x in text for x in secrets_)
    assert not any(x in client.post(f"/api/phones/{body['phone']['id']}/collars").text for x in secrets_)

    # The collars confirm the list by its number, in a message that must really be the collar's.
    ack = client.app.state.on_app_ack
    seq = sent["!a1b2c3d4"][1]
    client.app.state.on_status("!a1b2c3d4", {**GOOD, "apps": True})  # the base learns the collar's key
    ack("!a1b2c3d4", {"seq": seq, "count": 1, "pki": False, "sender_key": "a2V5"})  # not PKI: anyone could send it
    ack("!a1b2c3d4", {"seq": seq, "count": 1, "pki": True, "sender_key": "T1RIRVI="})  # another node's key
    ack("!a1b2c3d4", {"seq": seq - 5, "count": 1, "pki": True, "sender_key": "a2V5"})  # an older list
    ack("!99999999", {"seq": seq, "count": 1, "pki": True, "sender_key": "a2V5"})  # not a collar here
    assert client.get("/api/collars/!a1b2c3d4/apps").json()["synced"] is False
    ack("!a1b2c3d4", {"seq": seq, "count": 1, "pki": True, "sender_key": "a2V5"})
    assert client.get("/api/collars/!a1b2c3d4/apps").json()["synced"] is True
    c = client.get("/api/collars").json()
    assert c["!a1b2c3d4"]["apps_synced"] is True and c["!a1b2c3d4"]["app_keys"] == 1
    assert c["!0badf00d"]["apps_synced"] is False
    assert client.get("/api/phones").json()["synced"] == {"!a1b2c3d4": True, "!0badf00d": False}

    # Once confirmed, reports that agree send nothing more.
    count = len(link.app_keys)
    client.app.state.on_status("!a1b2c3d4", {**GOOD, "apps": True})
    assert len(link.app_keys) == count

    # A second phone gets its own key, and every collar gets both.
    r2 = client.post("/api/phones", json={})
    code2, _ = enrolled(client, r2.json()["code"])
    assert r2.json()["phone"]["name"] == "Phone 2" and code2["key"] != code["key"] and code2["home"] == code["home"]
    last = {node: keys for node, keys, _ in link.app_keys}
    assert last["!a1b2c3d4"] == [keys_for(code, "!a1b2c3d4"), keys_for(code2, "!a1b2c3d4")]
    assert last["!0badf00d"] == [keys_for(code, "!0badf00d"), keys_for(code2, "!0badf00d")]

    # Removing the first phone sends every collar the list without it: that revokes it.
    r = client.delete(f"/api/phones/{body['phone']['id']}")
    assert r.status_code == 200 and [p["id"] for p in r.json()["phones"]] == [r2.json()["phone"]["id"]]
    last = {node: (keys, s) for node, keys, s in link.app_keys}
    assert last["!a1b2c3d4"][0] == [keys_for(code2, "!a1b2c3d4")] and last["!a1b2c3d4"][1] > seq
    assert last["!0badf00d"][0] == [keys_for(code2, "!0badf00d")]
    assert client.delete(f"/api/phones/{body['phone']['id']}").status_code == 404
    # Removing the last one sends empty lists, and the base waits for the collars to confirm that too.
    r = client.delete(f"/api/phones/{r2.json()['phone']['id']}")
    assert r.json()["phones"] == [] and r.json()["synced"]["!a1b2c3d4"] is False and link.app_keys[-1][1] == []
    for node, keys, s in link.app_keys[-2:]:
        ack(node, {"seq": s, "count": 0, "pki": True, "sender_key": "a2V5"})
    assert client.get("/api/phones").json()["synced"]["!a1b2c3d4"] is True

    assert client.post("/api/phones/12345678/collars").status_code == 404
    assert client.post("/api/phones", json={"name": "x" * 41}).status_code == 400


def test_a_collar_added_later_trusts_the_linked_phones_and_they_can_catch_up(tmp_path):
    client, link = make(tmp_path)
    client.post("/api/collars", json={"node_id": "!a1b2c3d4", "name": "Rex"})
    phone = client.post("/api/phones", json={"name": "Ken"}).json()
    code, _ = enrolled(client, phone["code"])
    pid = phone["phone"]["id"]
    assert client.get("/api/phones").json()["phones"][0]["missing"] == []

    # Added from the page: the collar gets the phone's key straight away.
    client.post("/api/collars", json={"node_id": "!0badf00d", "name": "Bella"})
    assert link.app_keys[-1][:2] == ("!0badf00d", [keys_for(code, "!0badf00d")])
    # Found over USB or on the mesh: it gets the key with its first report.
    client.app.state.store.upsert_collar("!0000beef", "Max")
    client.app.state.on_status("!0000beef", GOOD)
    assert link.app_keys[-1][:2] == ("!0000beef", [keys_for(code, "!0000beef")])
    # And a simulated one, for the app's demo.
    sim_id = client.post("/api/sim", json={"name": "Sim", "lat": 40.0, "lon": -75.0}).json()["node_id"]
    assert client.get("/api/phones").json()["synced"][sim_id] is True

    # The phone does not know about them yet. The collar list brings it up to date: the same
    # base, every collar, and no key.
    assert sorted(client.get("/api/phones").json()["phones"][0]["missing"]) == sorted(["!0badf00d", "!0000beef", sim_id])
    r = client.post(f"/api/phones/{pid}/collars")
    assert r.status_code == 200 and r.json()["phones"][0]["missing"] == []
    listed = protocol.parse_home_pairing_code(r.json()["code"])
    assert listed["home"] == code["home"] and listed["key"] is None and listed["key_id"] is None
    assert [c["dog"] for c in listed["collars"]] == ["Bella", "Max", "Rex", "Sim"]
    assert [c["sim"] for c in listed["collars"]] == [False, False, False, True]

    # A collar whose node ID changed gets keys made for its new number.
    client.app.state.store.move_collar("!0000beef", "!0000cafe")
    client.app.state.on_status("!0000cafe", {**GOOD, "apps": True})
    assert link.app_keys[-1][:2] == ("!0000cafe", [keys_for(code, "!0000cafe")])


def test_phones_linked_to_one_collar_by_an_older_base_keep_working(tmp_path, monkeypatch):
    client, link = make(tmp_path)
    client.post("/api/collars", json={"node_id": "!a1b2c3d4", "name": "Rex"})
    client.post("/api/collars", json={"node_id": "!0badf00d", "name": "Bella"})
    st = client.app.state.store
    old = {"id": 0x1A2B3C4D, "name": "Old phone", "key": bytes(range(16)).hex(), "created": 1.0}
    st.set_collar_info("!a1b2c3d4", "apps", [old])
    st.set_collar_info("!a1b2c3d4", "apps_seq", 5)
    st.set_collar_info("!a1b2c3d4", "apps_acked", 5)
    # As the older base left it: confirmed, and nothing to send again.
    client.app.state.on_status("!a1b2c3d4", {**GOOD, "apps": True})
    assert not getattr(link, "app_keys", [])
    assert client.get("/api/collars").json()["!a1b2c3d4"]["apps"][0]["name"] == "Old phone"
    assert client.get("/api/phones").json()["room"] == 3

    # A new phone joins it on that collar, and alone on the other.
    code, _ = enrolled(client, client.post("/api/phones", json={}).json()["code"])
    last = {node: keys for node, keys, _ in link.app_keys}
    assert last["!a1b2c3d4"] == [(0x1A2B3C4D, bytes(range(16))), keys_for(code, "!a1b2c3d4")]
    assert last["!0badf00d"] == [keys_for(code, "!0badf00d")]
    # The old one is removed from its collar alone.
    r = client.delete("/api/collars/!a1b2c3d4/apps/1a2b3c4d")
    assert r.status_code == 200 and r.json()["apps"] == []
    assert link.app_keys[-1][:2] == ("!a1b2c3d4", [keys_for(code, "!a1b2c3d4")])
    assert client.delete("/api/collars/!a1b2c3d4/apps/1a2b3c4d").status_code == 404
    assert client.get("/api/phones").json()["room"] == 3


def test_a_page_cached_from_before_0_19_7_can_still_link_a_phone(tmp_path):
    client, link = make(tmp_path)
    # The page is always checked for changes, so an update reaches the browser.
    assert client.get("/").headers["cache-control"] == "no-cache"
    client.post("/api/collars", json={"node_id": "!a1b2c3d4", "name": "Rex"})
    client.post("/api/collars", json={"node_id": "!0badf00d", "name": "Bella"})
    # The older page's "Connect app" posts to the collar: the phone is linked to the whole base.
    r = client.post("/api/collars/!a1b2c3d4/apps", json={"name": "Ken"})
    assert r.status_code == 200
    body = r.json()
    assert body["app"]["name"] == "Ken" and body["sim"] is False and body["max"] == 4
    code, _ = enrolled(client, body["code"])
    assert [c["dog"] for c in code["collars"]] == ["Bella", "Rex"]
    assert [p["name"] for p in client.get("/api/phones").json()["phones"]] == ["Ken"]
    assert {node for node, _, _ in link.app_keys} == {"!a1b2c3d4", "!0badf00d"}
    assert client.post("/api/collars/!nope/apps", json={}).status_code == 404


def test_at_most_four_phones_per_collar(tmp_path):
    client, link = make(tmp_path)
    client.post("/api/collars", json={"node_id": "!a1b2c3d4", "name": "Rex"})
    for _ in range(4):
        assert client.post("/api/phones", json={}).status_code == 200
    assert client.post("/api/phones", json={}).status_code == 409
    assert len(link.app_keys[-1][1]) == 4
    protocol.decode_app_keys(link.sent[-1][1])  # and it still fits one message


def test_app_keys_are_sent_again_until_the_collar_has_them(tmp_path, monkeypatch):
    client, link = make(tmp_path)
    client.post("/api/collars", json={"node_id": "!a1b2c3d4", "name": "Rex"})
    now = [time.time()]
    monkeypatch.setattr(time, "time", lambda: now[0])

    # Made while the radio was unplugged: nothing could be sent, so the phone counts as not on the collar.
    link.connected = False
    r = client.post("/api/phones", json={"name": "Phone"})
    assert r.status_code == 200 and r.json()["synced"]["!a1b2c3d4"] is False and not getattr(link, "app_keys", [])
    link.connected = True
    client.app.state.on_status("!a1b2c3d4", GOOD)
    assert len(link.app_keys) == 1

    # No answer (collar firmware before 0.20 never gives one): again on later reports, further and
    # further apart, not with every report.
    client.app.state.on_status("!a1b2c3d4", GOOD)
    assert len(link.app_keys) == 1
    now[0] += 61
    client.app.state.on_status("!a1b2c3d4", GOOD)
    assert len(link.app_keys) == 2
    now[0] += 61
    client.app.state.on_status("!a1b2c3d4", GOOD)
    assert len(link.app_keys) == 2
    now[0] += 60
    client.app.state.on_status("!a1b2c3d4", GOOD)
    assert len(link.app_keys) == 3
    assert [k[2] for k in link.app_keys] == sorted({k[2] for k in link.app_keys})  # each with a larger number

    # Confirmed. Later the collar is erased by a full install and reports that it holds no keys:
    # it gets them again without anyone asking.
    client.app.state.on_app_ack("!a1b2c3d4", {"seq": link.app_keys[-1][2], "count": 1, "pki": True, "sender_key": "a2V5"})
    client.app.state.on_status("!a1b2c3d4", {**GOOD, "apps": True})
    assert len(link.app_keys) == 3
    now[0] += 5
    client.app.state.on_status("!a1b2c3d4", {**GOOD, "apps": False})
    assert len(link.app_keys) == 4 and link.app_keys[-1][1] == link.app_keys[0][1]


def test_a_collar_holding_keys_this_base_never_gave_it_is_told_to_drop_them(tmp_path):
    client, link = make(tmp_path)
    client.post("/api/collars", json={"node_id": "!a1b2c3d4", "name": "Rex"})
    client.app.state.on_status("!a1b2c3d4", GOOD)
    assert not getattr(link, "app_keys", [])  # no phones, and the collar agrees
    client.app.state.on_status("!a1b2c3d4", {**GOOD, "apps": True})  # set up on another base before
    assert link.app_keys[-1][1] == []


def test_removing_a_collar_takes_its_phones_off_it(tmp_path):
    client, link = make(tmp_path)
    client.post("/api/collars", json={"node_id": "!a1b2c3d4", "name": "Rex"})
    client.post("/api/phones", json={})
    assert client.delete("/api/collars/!a1b2c3d4").status_code == 200
    assert link.app_keys[-1] == ("!a1b2c3d4", [], link.app_keys[-1][2]) and len(link.app_keys) == 2


def test_a_simulated_collar_can_be_linked_for_trying_the_app(tmp_path):
    client, link = make(tmp_path)
    node_id = client.post("/api/sim", json={"name": "Sim", "lat": 40.0, "lon": -75.0}).json()["node_id"]
    r = client.post("/api/phones", json={"name": "Phone"})
    assert r.status_code == 200 and r.json()["synced"][node_id] is True
    assert enrolled(client, r.json()["code"])[0]["collars"][0]["sim"] is True
    assert not getattr(link, "app_keys", [])  # nothing goes on the air for a simulated collar


def test_in_bluetooth_range_from_the_collars_anchor_reports(tmp_path):
    client, link = make(tmp_path)
    client.post("/api/collars", json={"node_id": "!a1b2c3d4", "name": "Rex"})
    on_status, on_anchor = client.app.state.on_status, link.on_anchor
    on_status("!a1b2c3d4", GOOD)
    heard = {"in_range": True, "rssi": -68, "threshold": -75, "pki": True, "sender_key": "a2V5"}
    # Home mode off: nothing to show, whatever the collar says.
    on_anchor("!a1b2c3d4", heard)
    c = client.get("/api/collars").json()["!a1b2c3d4"]
    assert c["anchor_heard"] is None and c["home_mode"] is False

    client.put("/api/home-anchor", json={"kind": "base", "rssi": -75})
    c = client.get("/api/collars").json()["!a1b2c3d4"]
    assert c["home_mode"] is True and c["anchor_heard"]["in_range"] is True and c["anchor_heard"]["rssi"] == -68
    assert client.get("/api/home-anchor").json()["collars"][0]["in_range"] is True
    # A report while in range goes in the log as such.
    on_status("!a1b2c3d4", GOOD)
    assert client.get("/api/collars/!a1b2c3d4/log").json()["entries"][-1]["in_range"] is True
    # Not from the collar's own key: ignored.
    on_anchor("!a1b2c3d4", {**heard, "in_range": False, "pki": False})
    assert client.get("/api/collars").json()["!a1b2c3d4"]["anchor_heard"]["in_range"] is True
    on_anchor("!a1b2c3d4", {**heard, "in_range": False, "rssi": -85})
    assert client.get("/api/collars").json()["!a1b2c3d4"]["anchor_heard"] == {
        "in_range": False, "rssi": -85, "threshold": -75, "at": pytest.approx(time.time(), abs=5)}
    # Reports going on long after the last word on the anchor (firmware put back to an older one):
    # it no longer counts.
    on_anchor("!a1b2c3d4", heard)
    store_c = client.app.state.store.collar("!a1b2c3d4")
    client.app.state.store.set_collar_info("!a1b2c3d4", "anchor_heard", {**store_c["anchor_heard"], "at": time.time() - 3600})
    on_status("!a1b2c3d4", GOOD)
    assert client.get("/api/collars").json()["!a1b2c3d4"]["anchor_heard"] is None


def test_home_anchor_is_sent_to_collars_and_checked(tmp_path):
    client, link = make(tmp_path)
    client.post("/api/collars", json={"node_id": "!a1b2c3d4", "name": "Rex"})
    client.put("/api/collars/!a1b2c3d4/fences", json=FENCE)
    # Nothing set yet: home mode is off. The settings still go, for the GPS interval inside the
    # fences, with an anchor of kind NONE (home mode off) in front of it.
    assert client.get("/api/home-anchor").json()["kind"] == "off"
    client.app.state.on_status("!a1b2c3d4", {**GOOD, "numbered": True})
    assert link.anchors == [protocol.HomeAnchor()] and link.gps_inside == [protocol.DEFAULT_GPS_INSIDE_S]

    bad = [{"kind": "beacon", "address": "nope"}, {"kind": "moon"}, {"kind": "base", "rssi": -20},
           {"kind": "base", "lat": 40.0}, {"kind": "base", "gps_restart_s": 5}]
    for body in bad:
        assert client.put("/api/home-anchor", json=body).status_code == 400, body

    r = client.put("/api/home-anchor", json={"kind": "beacon", "address": "aa-bb-cc-01-02-03", "rssi": -85,
                                             "lat": 40.001, "lon": -74.999})  # the yard's middle
    assert r.status_code == 200
    a = r.json()
    assert a["sent_to"] == ["!a1b2c3d4"] and a["address"] == "AA:BB:CC:01:02:03" and a["position"] == [40.001, -74.999]
    assert link.anchors[-1] == protocol.HomeAnchor(protocol.AnchorKind.BEACON, "AA:BB:CC:01:02:03", -85)
    assert link.config_seqs[-1] > 0  # the anchor always goes numbered
    # The check: how far it is from the anchor to the bands, against how far a running dog gets.
    row = a["collars"][0]
    assert row["name"] == "Rex" and row["room_m"] > 0 and a["need_m"] > a["range_m"] > 0
    assert row["ok"] == (row["room_m"] >= a["need_m"])

    # Sent once: later reports do not send it again, until it changes.
    n = len(link.anchors)
    client.app.state.on_status("!a1b2c3d4", {**GOOD, "numbered": True})
    assert len(link.anchors) == n
    client.put("/api/home-anchor", json={"kind": "base", "rssi": -75})
    assert link.anchors[-1] == protocol.HomeAnchor(protocol.AnchorKind.BASE_RADIO, "", -75)
    # With the radio's MAC address once known: the collar finds the radio by its end. A collar
    # already sent the anchor without it gets it again with its next report.
    link.base_mac = lambda: "34:85:18:AB:CD:01"
    client.app.state.on_status("!a1b2c3d4", {**GOOD, "numbered": True})
    assert link.anchors[-1] == protocol.HomeAnchor(protocol.AnchorKind.BASE_RADIO, "34:85:18:AB:CD:01", -75)
    # An ESP32 base radio has its Bluetooth off while the base uses it by USB (Meshtastic's serial
    # API); an nRF52 one keeps it on.
    link.base_info = lambda: {"connection": "USB /dev/ttyACM0", "has_wifi": True, "bluetooth": True}
    assert any("ESP32" in w for w in client.get("/api/home-anchor").json()["warnings"])
    link.base_info = lambda: {"connection": "USB /dev/ttyACM0", "has_wifi": False, "bluetooth": True}
    assert not any("ESP32" in w for w in client.get("/api/home-anchor").json()["warnings"])
    # The report interval goes with it, and the anchor with the interval.
    client.patch("/api/collars/!a1b2c3d4", json={"report_s": 300})
    assert link.anchors[-1].kind == protocol.AnchorKind.BASE_RADIO
    # Turning it off tells the collars.
    client.put("/api/home-anchor", json={"kind": "off"})
    assert link.anchors[-1].kind == protocol.AnchorKind.NONE
    assert client.get("/api/home-anchor").json()["collars"] == []

    # A collar reporting that it is home.
    client.app.state.on_status("!a1b2c3d4", {**GOOD, "numbered": True, "home": True})
    assert client.get("/api/collars").json()["!a1b2c3d4"]["status"]["home"] is True


def test_saving_home_mode_rereads_home_assistants_home(tmp_path, monkeypatch):
    from geocollar_base import geo

    home = [{"lat": 40.001, "lon": -74.999}]
    asked = []
    monkeypatch.setattr(geo, "ha_home", lambda: asked.append(1) or home[0])
    client, _ = make(tmp_path)
    node_id = client.post("/api/sim", json={"name": "Sim", "lat": 40.0, "lon": -75.0}).json()["node_id"]
    client.put(f"/api/collars/{node_id}/fences", json=FENCE)
    body = {"kind": "base", "rssi": -75}  # at the home location
    client.put("/api/home-anchor", json=body)
    sim_collar = client.app.state.sim.collars[node_id]
    a = client.get("/api/home-anchor").json()
    assert a["position"] == [40.001, -74.999] and a["position_set"] is False
    assert sim_collar.anchor_at == (40.001, -74.999)
    room = a["collars"][0]["room_m"]

    # The home is moved in Home Assistant. Home Assistant is not asked again by itself: showing
    # the card, or the collars reporting, keep the home the base has.
    home[0] = {"lat": 40.0015, "lon": -74.9985}
    n = len(asked)
    assert client.get("/api/home-anchor").json()["position"] == [40.001, -74.999]
    client.app.state.on_status(node_id, {**GOOD, "numbered": True})
    assert len(asked) == n and sim_collar.anchor_at == (40.001, -74.999)

    # Saving the home mode setting asks it again: the anchor, the distance to the bands and the
    # simulated collar move to the new home.
    a = client.put("/api/home-anchor", json=body).json()
    assert a["position"] == [40.0015, -74.9985] and a["collars"][0]["room_m"] != room
    assert sim_collar.anchor_at == (40.0015, -74.9985)

    # Home Assistant out of reach when saving: the last home it gave stands.
    home[0] = None
    assert client.put("/api/home-anchor", json=body).json()["position"] == [40.0015, -74.9985]

    # An anchor the owner placed on the map stays where it was put, and Home Assistant isn't asked.
    home[0] = {"lat": 41.0, "lon": -74.0}
    n = len(asked)
    client.put("/api/home-anchor", json={**body, "lat": 40.001, "lon": -74.999})
    assert client.get("/api/home-anchor").json()["position"] == [40.001, -74.999]
    assert sim_collar.anchor_at == (40.001, -74.999) and len(asked) == n


def test_log_and_trail_only_where_the_dog_was(tmp_path):
    """A report from a collar at home (GPS off) repeats its last fix, and one whose fix had fewer
    satellites than it needs is no fix at all: neither goes on the trail or in the log as a position."""
    client, _ = make(tmp_path)
    app = client.app
    client.post("/api/collars", json={"node_id": "!a1b2c3d4", "name": "Rex"})
    base = {"state": "INSIDE", "fence_version": 0, "battery_pct": 88, "lat": 40.001, "lon": -75.001, "pdop": 1.2,
            "sats": 14, "clearance_m": 40, "no_fix": False, "pki": True, "sender_key": "a2V5a1"}
    app.state.on_status("!a1b2c3d4", base)
    app.state.on_status("!a1b2c3d4", {**base, "home": True})
    app.state.on_status("!a1b2c3d4", {**base, "lat": 40.003, "lon": -75.003, "sats": 9})
    first, home, weak = client.get("/api/collars/!a1b2c3d4/log").json()["entries"]
    assert first["lat"] == 40.001 and "home" not in first
    assert home["home"] is True and "lat" not in home
    assert "lat" not in weak and weak["sats"] == 9
    c = client.get("/api/collars").json()["!a1b2c3d4"]
    assert len(c["track"]) == 1
    assert c["status"]["no_fix"] and c["status"]["few_sats"] and c["status"]["lat"] == 40.001
    # 12 is enough.
    app.state.on_status("!a1b2c3d4", {**base, "lat": 40.003, "lon": -75.003, "sats": 12})
    assert client.get("/api/collars").json()["!a1b2c3d4"]["status"]["lat"] == 40.003


def _wait_resends(client):
    for t in list(client.app.state.background.get("threads", [])):
        t.join(5)


def test_fences_go_again_until_the_collar_has_them(tmp_path):
    # A fence packet lost on the mesh, or fences saved while the radio was away, leave the collar
    # on its old fences: the base sends them again when a report shows another version.
    client, link = make(tmp_path)
    client.post("/api/collars", json={"node_id": "!a1b2c3d4", "name": "Rex"})
    link.connected = False
    assert client.put("/api/collars/!a1b2c3d4/fences", json=FENCE).json() == {"fence_version": 1, "chunks_sent": 0}
    link.connected = True
    report = {"state": "INSIDE", "fence_version": 0, "pki": True, "sender_key": "S0VZ"}
    fences = lambda: [d for n, d in link.sent if d[1] == protocol.MsgType.FENCE_CHUNK]  # noqa: E731
    client.app.state.on_status("!a1b2c3d4", dict(report))
    _wait_resends(client)
    assert len(fences()) == 1 and fences()[0][2:4] == (1).to_bytes(2, "little")
    # Not again straight away: the next try waits a while, longer each time.
    client.app.state.on_status("!a1b2c3d4", dict(report))
    _wait_resends(client)
    assert len(fences()) == 1
    sent = client.get("/api/collars").json()["!a1b2c3d4"]["fences_sent"]
    assert sent["version"] == 1 and sent["tries"] == 1
    # Once the collar has them, nothing more goes.
    client.app.state.store.set_collar_info("!a1b2c3d4", "fences_sent", {**sent, "at": 0})
    client.app.state.on_status("!a1b2c3d4", {**report, "fence_version": 1})
    _wait_resends(client)
    assert len(fences()) == 1


def test_fences_resent_past_a_newer_version_on_the_collar(tmp_path):
    # A base restored from an older backup: the collar holds a later version and would refuse the
    # base's, so the same fences go with a version past the collar's.
    client, link = make(tmp_path)
    client.post("/api/collars", json={"node_id": "!a1b2c3d4", "name": "Rex"})
    client.put("/api/collars/!a1b2c3d4/fences", json=FENCE)
    client.app.state.store.set_collar_info("!a1b2c3d4", "fences_sent", None)
    link.sent.clear()
    client.app.state.on_status("!a1b2c3d4", {"state": "INSIDE", "fence_version": 9, "pki": True, "sender_key": "S0VZ"})
    _wait_resends(client)
    chunks = [d for n, d in link.sent if d[1] == protocol.MsgType.FENCE_CHUNK]
    assert len(chunks) == 1 and int.from_bytes(chunks[0][2:4], "little") == 10
    assert client.get("/api/collars").json()["!a1b2c3d4"]["fence_version"] == 10


def test_phone_api_refuses_a_huge_chunked_body(tmp_path):
    client, _ = make(tmp_path)
    phone = TestClient(client.app.state.phone_app)
    r = phone.post(papi.PREFIX + "/collars", content=(b"x" * 4096 for _ in range(100)),
                   headers={"content-type": "application/json"})
    assert r.status_code == 413 and r.json()["code"] == "too_large"  # the API's own error, as documented
    r = client.post(papi.PREFIX + "/collars", content=(b"x" * 4096 for _ in range(100)),
                    headers={"content-type": "application/json"})
    assert r.status_code == 413 and r.json()["code"] == "too_large"


def test_page_answers_only_by_a_local_name(tmp_path):
    # Another website reaching the base by DNS rebinding sends its own name as Host, and an
    # Origin to match: same_site lets that through, the name check does not.
    client, link = make(tmp_path)
    client.post("/api/collars", json={"node_id": "!a1b2c3d4", "name": "Rex"})
    for host in ("192.168.1.5:8099", "127.0.0.1", "localhost:8099", "[fd00::5]:8099", "geocollar", "pi.local",
                 "base.lan:8099", "a0d7b954-geocollar-base:8099"):
        assert client.get("/api/collars", headers={"host": host}).status_code == 200, host
    evil = {"host": "evil.example.com:8099", "origin": "http://evil.example.com:8099"}
    assert client.get("/api/collars", headers=evil).status_code == 403
    r = client.post("/api/collars/!a1b2c3d4/command", json={"action": "beep"}, headers=evil)
    assert r.status_code == 403 and not [m for n, m in link.sent if m[1] == protocol.MsgType.COMMAND]
    assert client.get("/", headers=evil).status_code == 403
    with pytest.raises(Exception):
        with client.websocket_connect("/api/firmware/setup-web", headers=evil):
            pass
    # The phone API is sealed with each phone's key, and reached by public names: left alone.
    assert client.post(papi.PREFIX + "/collars", json={"phone": "00000000", "iv": "AAAAAAAAAAAAAAAA", "ct": "AA"},
                       headers=evil).status_code == 401


def test_page_answers_to_names_the_owner_lists(tmp_path):
    link = FakeLink()
    client = TestClient(create_app({"data_dir": str(tmp_path), "allowed_hosts": "GeoCollar.example.com, other.example"},
                                   link=link))
    assert client.get("/api/collars", headers={"host": "geocollar.example.com"}).status_code == 200
    assert client.get("/api/collars", headers={"host": "other.example:443"}).status_code == 200
    assert client.get("/api/collars", headers={"host": "evil.example.com"}).status_code == 403


def test_in_home_assistant_other_apps_are_refused(tmp_path, monkeypatch):
    from geocollar_base.app import PageGuard

    async def ok(scope, receive, send):
        await send({"type": "http.response.start", "status": 200, "headers": []})
        await send({"type": "http.response.body", "body": b""})

    guard = PageGuard(ok, in_ha=True)

    def scope(ip, path="/api/collars", host=b"172.30.33.4:8099"):
        return {"type": "http", "path": path, "client": (ip, 40000), "headers": [(b"host", host)]}

    assert guard.refused(scope("172.30.32.2")) is None  # the sidebar, through ingress
    # Ingress passes on the name Home Assistant was opened by, a public one included.
    assert guard.refused(scope("172.30.32.2", host=b"abc123.ui.nabu.casa")) is None
    assert guard.refused(scope("172.30.32.2", host=b"myhome.duckdns.org:8123")) is None
    # Home Assistant's own address is also where a port opened on the Network tab arrives from.
    assert "not a local one" in guard.refused(scope("172.30.32.1", host=b"evil.example.com"))
    assert guard.refused(scope("172.30.32.1")) is None  # Home Assistant: the GeoCollar integration
    assert guard.refused(scope("192.168.1.20")) is None  # a port opened on the Network tab
    assert "another app" in guard.refused(scope("172.30.33.7"))
    assert guard.refused(scope("172.30.33.7", papi.PREFIX + "/collars")) is None
    assert PageGuard(ok).refused(scope("172.30.33.7")) is None  # Docker: no such network
