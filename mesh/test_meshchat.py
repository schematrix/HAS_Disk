"""Offline tests for meshchat.py auto-reply and !durum status command."""

import importlib
import sqlite3
import threading
from types import SimpleNamespace

import pytest
from meshtastic.protobuf import portnums_pb2

import meshchat

HUB_ID = "!11111111"
HUB_NAME = "Base"
FIELD_ID = "!22222222"
OTHER_ID = "!33333333"


@pytest.fixture(autouse=True)
def use_test_sensors(tmp_path, monkeypatch):
    monkeypatch.setattr(meshchat, "THERMAL_PATH", str(tmp_path / "temp"))
    monkeypatch.setattr(meshchat, "UPTIME_PATH", str(tmp_path / "uptime"))


class FakeInterface:
    def __init__(self, my_id=HUB_ID, long_name=HUB_NAME, short_name="BASE"):
        self.my_id = my_id
        self.long_name = long_name
        self.short_name = short_name
        self.isConnected = threading.Event()
        self.isConnected.set()
        self.nodes = {
            my_id: {"user": {"id": my_id, "longName": long_name, "shortName": short_name}},
            FIELD_ID: {"user": {"id": FIELD_ID, "longName": "Field", "shortName": "FLD"}},
            OTHER_ID: {"user": {"id": OTHER_ID, "longName": "Other", "shortName": "OTHR"}},
        }
        self.sent = []
        self._next_id = 9000

    def getMyNodeInfo(self):
        return {"user": {"id": self.my_id, "longName": self.long_name, "shortName": self.short_name}}

    def sendData(
        self,
        data,
        destinationId="^all",
        portNum=None,
        wantAck=False,
        onResponse=None,
        onResponseAckPermitted=False,
        channelIndex=0,
        **kwargs,
    ):
        self._next_id += 1
        record = {
            "id": self._next_id,
            "data": data,
            "text": data.decode("utf-8"),
            "destinationId": destinationId,
            "portNum": portNum,
            "wantAck": wantAck,
            "onResponse": onResponse,
            "onResponseAckPermitted": onResponseAckPermitted,
            "channelIndex": channelIndex,
        }
        self.sent.append(record)
        return SimpleNamespace(id=self._next_id)


def make_radio(tmp_path, *, auto_ack=True, status_cmd=True, reply_cooldown=5.0):
    store = meshchat.Store(str(tmp_path / "meshchat.db"))
    radio = meshchat.Radio(
        store,
        auto_ack=auto_ack,
        status_cmd=status_cmd,
        reply_cooldown=reply_cooldown,
    )
    fake = FakeInterface()
    radio.iface = fake
    return radio, store, fake


def make_packet(text, *, from_id=FIELD_ID, to_id=HUB_ID, packet_id=1, channel=0):
    pkt = {
        "id": packet_id,
        "fromId": from_id,
        "channel": channel,
        "decoded": {"portnum": "TEXT_MESSAGE_APP", "text": text},
    }
    if to_id is not None:
        pkt["toId"] = to_id
    return pkt


def test_dm_auto_ack_sends_and_stores_reply_with_delivery_status(tmp_path):
    radio, store, fake = make_radio(tmp_path, auto_ack=True, status_cmd=False)

    radio.on_text(make_packet("merhaba dunya", packet_id=101, channel=2))

    assert len(fake.sent) == 1
    sent = fake.sent[0]
    assert sent["text"] == "alindi: merhaba dunya"
    assert sent["text"].isascii()
    assert sent["destinationId"] == FIELD_ID
    assert sent["wantAck"] is True
    assert sent["onResponseAckPermitted"] is True
    assert sent["channelIndex"] == 2
    assert sent["portNum"] == portnums_pb2.PortNum.TEXT_MESSAGE_APP

    msgs = store.since(0, 10)
    assert len(msgs) == 2
    incoming, outgoing = msgs
    assert incoming["direction"] == "in"
    assert incoming["text"] == "merhaba dunya"
    assert outgoing["direction"] == "out"
    assert outgoing["from_id"] == HUB_ID
    assert outgoing["to_id"] == FIELD_ID
    assert outgoing["channel"] == 2
    assert outgoing["text"] == "alindi: merhaba dunya"
    assert outgoing["packet_id"] == sent["id"]
    assert outgoing["status"] == "sent"

    # Delivery status callback transitions outgoing message status.
    sent["onResponse"]({"decoded": {"routing": {"errorReason": "NONE"}}})
    assert store.updated_statuses([outgoing["id"]]) == {outgoing["id"]: "relayed"}

    sent["onResponse"]({"decoded": {"routing": {"errorReason": "MAX_RETRANSMIT"}}})
    assert store.updated_statuses([outgoing["id"]]) == {outgoing["id"]: "unheard"}

    sent["onResponse"]({"decoded": {"routing": {"errorReason": "NO_ROUTE"}}})
    assert store.updated_statuses([outgoing["id"]]) == {outgoing["id"]: "failed"}


def test_dm_auto_ack_truncates_text_to_40_chars(tmp_path):
    radio, _, fake = make_radio(tmp_path, auto_ack=True, status_cmd=False)
    long_msg = "abcdefghijklmnopqrstuvwxyz0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"

    radio.on_text(make_packet(long_msg, packet_id=102))

    assert len(fake.sent) == 1
    assert fake.sent[0]["text"] == f"alindi: {long_msg[:40]}"


def test_durum_replies_with_ascii_status_line(tmp_path, monkeypatch):
    thermal = tmp_path / "temp"
    uptime = tmp_path / "uptime"
    thermal.write_text("48200\n", encoding="utf-8")
    uptime.write_text("44280.00 100.00\n", encoding="utf-8")
    monkeypatch.setattr(meshchat, "THERMAL_PATH", str(thermal))
    monkeypatch.setattr(meshchat, "UPTIME_PATH", str(uptime))

    radio, store, fake = make_radio(tmp_path, auto_ack=False, status_cmd=True)
    radio.on_text(make_packet("  !DuRuM  ", packet_id=201, channel=3))

    assert len(fake.sent) == 1
    sent = fake.sent[0]
    assert sent["text"] == "Base OK | 48.2C | acik 12.3 saat"
    assert sent["text"].isascii()
    assert sent["destinationId"] == FIELD_ID
    assert sent["wantAck"] is True
    assert sent["channelIndex"] == 3

    outgoing = [m for m in store.since(0, 10) if m["direction"] == "out"]
    assert len(outgoing) == 1
    assert outgoing[0]["text"] == "Base OK | 48.2C | acik 12.3 saat"
    assert outgoing[0]["to_id"] == FIELD_ID
    assert outgoing[0]["channel"] == 3


def test_durum_missing_sys_files_shows_question_marks(tmp_path, monkeypatch):
    monkeypatch.setattr(meshchat, "THERMAL_PATH", str(tmp_path / "missing_temp"))
    monkeypatch.setattr(meshchat, "UPTIME_PATH", str(tmp_path / "missing_uptime"))

    radio, _, fake = make_radio(tmp_path, auto_ack=False, status_cmd=True)
    radio.on_text(make_packet("!durum", packet_id=202))

    assert len(fake.sent) == 1
    assert fake.sent[0]["text"] == "Base OK | ?C | acik ? saat"
    assert fake.sent[0]["text"].isascii()


def test_broadcast_gets_no_reply(tmp_path):
    radio, store, fake = make_radio(tmp_path, auto_ack=True, status_cmd=True)

    radio.on_text(make_packet("herkese selam", to_id="^all", packet_id=301))
    radio.on_text(make_packet("!durum", to_id="^all", packet_id=302))
    radio.on_text(make_packet("no toId broadcast", to_id=None, packet_id=303))
    radio.on_text(make_packet("dm to third node", to_id=OTHER_ID, packet_id=304))

    assert fake.sent == []
    assert len(store.since(0, 10)) == 4

    # Positive control: a DM to us on the same radio does get a reply.
    radio.on_text(make_packet("direct ping", to_id=HUB_ID, packet_id=305))
    assert len(fake.sent) == 1
    assert fake.sent[0]["text"] == "alindi: direct ping"


def test_own_packet_gets_no_reply(tmp_path):
    radio, store, fake = make_radio(tmp_path, auto_ack=True, status_cmd=True)

    radio.on_text(make_packet("kendi paketim", from_id=HUB_ID, to_id=HUB_ID, packet_id=401))
    radio.on_text(make_packet("!durum", from_id=HUB_ID, to_id=HUB_ID, packet_id=402))

    assert fake.sent == []
    assert store.since(0, 10) == []

    # Positive control: a DM from another node gets a reply.
    radio.on_text(make_packet("from field", from_id=FIELD_ID, to_id=HUB_ID, packet_id=403))
    assert len(fake.sent) == 1
    assert fake.sent[0]["text"] == "alindi: from field"


def test_duplicate_packet_id_gets_one_reply(tmp_path, monkeypatch):
    clock = [100.0]
    monkeypatch.setattr(meshchat.time, "monotonic", lambda: clock[0])

    radio, store, fake = make_radio(tmp_path, auto_ack=True, status_cmd=True, reply_cooldown=5.0)
    pkt = make_packet("tekrar gelen", packet_id=501)

    radio.on_text(pkt)
    # Advance well past cooldown so only packet-id deduplication prevents a second reply.
    clock[0] = 200.0
    radio.on_text(pkt)

    assert len(fake.sent) == 1
    assert fake.sent[0]["text"] == "alindi: tekrar gelen"
    outgoing = [m for m in store.since(0, 10) if m["direction"] == "out"]
    assert len(outgoing) == 1


def test_loop_guard_blocks_alindi_and_status_lines(tmp_path):
    radio, store, fake = make_radio(tmp_path, auto_ack=True, status_cmd=True, reply_cooldown=0.0)

    radio.on_text(make_packet("alindi: selam", packet_id=601))
    radio.on_text(make_packet("ALINDI: buyuk harf", packet_id=602))
    radio.on_text(make_packet("Base OK | 48.2C | acik 12.3 saat", packet_id=603))
    radio.on_text(make_packet("OtherHub OK | ?C | acik ? saat", packet_id=604))

    assert fake.sent == []
    assert len(store.since(0, 10)) == 4

    # Positive control: a normal DM still gets a reply.
    radio.on_text(make_packet("normal mesaj", packet_id=605))
    assert len(fake.sent) == 1
    assert fake.sent[0]["text"] == "alindi: normal mesaj"


def test_rate_limit_per_sender(tmp_path, monkeypatch):
    clock = [100.0]
    monkeypatch.setattr(meshchat.time, "monotonic", lambda: clock[0])

    radio, _, fake = make_radio(tmp_path, auto_ack=True, status_cmd=True, reply_cooldown=5.0)

    radio.on_text(make_packet("birinci", from_id=FIELD_ID, packet_id=701))
    clock[0] = 102.0
    radio.on_text(make_packet("ikinci hizli", from_id=FIELD_ID, packet_id=702))
    # Different sender is not blocked by FIELD_ID's cooldown.
    radio.on_text(make_packet("baska dugum", from_id=OTHER_ID, packet_id=703))
    # Once 5 seconds pass, FIELD_ID can get a reply again.
    clock[0] = 105.0
    radio.on_text(make_packet("ucuncu", from_id=FIELD_ID, packet_id=704))

    assert [(s["destinationId"], s["text"]) for s in fake.sent] == [
        (FIELD_ID, "alindi: birinci"),
        (OTHER_ID, "alindi: baska dugum"),
        (FIELD_ID, "alindi: ucuncu"),
    ]


def test_env_flags_default_off_and_opt_in(tmp_path, monkeypatch):
    try:
        # Default (unset): both off -> no replies.
        monkeypatch.delenv("MESHCHAT_AUTO_ACK", raising=False)
        monkeypatch.delenv("MESHCHAT_STATUS_CMD", raising=False)
        importlib.reload(meshchat)
        assert meshchat.AUTO_ACK is False
        assert meshchat.STATUS_CMD is False

        # Explicit "0": still off -> no replies.
        monkeypatch.setenv("MESHCHAT_AUTO_ACK", "0")
        monkeypatch.setenv("MESHCHAT_STATUS_CMD", "0")
        importlib.reload(meshchat)
        assert meshchat.AUTO_ACK is False
        assert meshchat.STATUS_CMD is False

        store_off = meshchat.Store(str(tmp_path / "off.db"))
        radio_off = meshchat.Radio(store_off)
        fake_off = FakeInterface()
        radio_off.iface = fake_off
        radio_off.on_text(make_packet("selam", packet_id=801))
        radio_off.on_text(make_packet("!durum", packet_id=802))
        assert fake_off.sent == []
        assert len(store_off.since(0, 10)) == 2

        # Opt-in via env vars (=1): both active -> replies sent.
        monkeypatch.setenv("MESHCHAT_AUTO_ACK", "1")
        monkeypatch.setenv("MESHCHAT_STATUS_CMD", "1")
        importlib.reload(meshchat)
        assert meshchat.AUTO_ACK is True
        assert meshchat.STATUS_CMD is True

        thermal = tmp_path / "temp"
        uptime = tmp_path / "uptime"
        thermal.write_text("50000\n", encoding="utf-8")
        uptime.write_text("7200.0 0.0\n", encoding="utf-8")
        monkeypatch.setattr(meshchat, "THERMAL_PATH", str(thermal))
        monkeypatch.setattr(meshchat, "UPTIME_PATH", str(uptime))

        store_on = meshchat.Store(str(tmp_path / "on.db"))
        radio_on = meshchat.Radio(store_on, reply_cooldown=0.0)
        fake_on = FakeInterface()
        radio_on.iface = fake_on
        radio_on.on_text(make_packet("selam", packet_id=803))
        radio_on.on_text(make_packet("!durum", packet_id=804))
        assert [s["text"] for s in fake_on.sent] == [
            "alindi: selam",
            "Base OK | 50.0C | acik 2.0 saat",
        ]
    finally:
        monkeypatch.delenv("MESHCHAT_AUTO_ACK", raising=False)
        monkeypatch.delenv("MESHCHAT_STATUS_CMD", raising=False)
        importlib.reload(meshchat)


def test_flag_isolation(tmp_path, monkeypatch):
    thermal = tmp_path / "temp"
    uptime = tmp_path / "uptime"
    thermal.write_text("40000\n", encoding="utf-8")
    uptime.write_text("3600.0 0.0\n", encoding="utf-8")
    monkeypatch.setattr(meshchat, "THERMAL_PATH", str(thermal))
    monkeypatch.setattr(meshchat, "UPTIME_PATH", str(uptime))

    # Only STATUS_CMD=1: !durum replies, ordinary DM does not.
    radio_status, _, fake_status = make_radio(tmp_path / "s", auto_ack=False, status_cmd=True)
    radio_status.on_text(make_packet("merhaba", packet_id=901))
    radio_status.on_text(make_packet("!durum", packet_id=902))
    assert [s["text"] for s in fake_status.sent] == ["Base OK | 40.0C | acik 1.0 saat"]

    # Only AUTO_ACK=1: !durum is treated as a regular message and gets alindi:.
    radio_ack, _, fake_ack = make_radio(tmp_path / "a", auto_ack=True, status_cmd=False)
    radio_ack.on_text(make_packet("!durum", packet_id=903))
    assert [s["text"] for s in fake_ack.sent] == ["alindi: !durum"]


@pytest.mark.parametrize("message", ["!durum", "ş" * 13])
def test_reply_byte_limit_before_cooldown(tmp_path, monkeypatch, message):
    thermal = tmp_path / "temp"
    uptime = tmp_path / "uptime"
    thermal.write_text("48200")
    uptime.write_text("44280 0")
    monkeypatch.setattr(meshchat, "THERMAL_PATH", str(thermal))
    monkeypatch.setattr(meshchat, "UPTIME_PATH", str(uptime))
    monkeypatch.setattr(meshchat, "MAX_BYTES", 32)
    monkeypatch.setattr(meshchat.time, "monotonic", lambda: 100.0)
    radio, store, fake = make_radio(tmp_path)
    fake.long_name = "Çatı"

    radio.on_text(make_packet(message, packet_id=1))
    assert fake.sent == []
    assert [m["direction"] for m in store.since(0, 10)] == ["in"]

    fake.long_name = "Base"
    fitting = message if message == "!durum" else "ş" * 12
    radio.on_text(make_packet(fitting, packet_id=2))
    assert [len(s["data"]) for s in fake.sent] == [32]
    assert meshchat.is_auto_reply(fake.sent[0]["text"])


@pytest.mark.parametrize("sender", ["^all", "!ffffffff", "!FFFFFFFF", "!00000000", "!bad"])
def test_no_reply_to_invalid_sender(tmp_path, sender):
    radio, _, fake = make_radio(tmp_path)
    radio.on_text(make_packet("!durum", from_id=sender))
    assert fake.sent == []


def test_durum_and_receipts_share_sender_cooldown(tmp_path, monkeypatch):
    clock = [100.0]
    monkeypatch.setattr(meshchat.time, "monotonic", lambda: clock[0])
    radio, _, fake = make_radio(tmp_path)
    radio.on_text(make_packet("!durum", packet_id=1))
    clock[0] += 1
    radio.on_text(make_packet("ping", packet_id=2))
    radio.on_text(make_packet("!durum", packet_id=3, from_id=OTHER_ID))
    clock[0] += 4
    radio.on_text(make_packet("pong", packet_id=4))
    clock[0] += 1
    radio.on_text(make_packet("!durum", packet_id=5))
    assert [s["destinationId"] for s in fake.sent] == [FIELD_ID, OTHER_ID, FIELD_ID]
    assert fake.sent[-1]["text"] == "alindi: pong"


def test_receipt_requires_committed_inbox_row(tmp_path, monkeypatch):
    radio, store, fake = make_radio(tmp_path, reply_cooldown=0)
    observed = []
    send = fake.sendData

    def record_send(*args, **kwargs):
        with sqlite3.connect(tmp_path / "meshchat.db") as reader:
            observed.append(reader.execute("SELECT packet_id FROM messages WHERE direction='in'").fetchall())
        return send(*args, **kwargs)

    monkeypatch.setattr(fake, "sendData", record_send)
    radio.on_text(make_packet("ping", packet_id=1))
    assert observed == [[(1,)]]
    store.db.execute(
        "CREATE TRIGGER reject_insert BEFORE INSERT ON messages "
        "WHEN NEW.direction='in' BEGIN SELECT RAISE(ABORT, 'storage error'); END"
    )
    radio.on_text(make_packet("ping", packet_id=2))
    assert len(fake.sent) == 1


def test_post_send_storage_error_keeps_cooldown(tmp_path, monkeypatch):
    clock = [100.0]
    monkeypatch.setattr(meshchat.time, "monotonic", lambda: clock[0])
    radio, store, fake = make_radio(tmp_path)
    store.db.execute(
        "CREATE TRIGGER reject_update BEFORE UPDATE ON messages "
        "BEGIN SELECT RAISE(ABORT, 'update denied'); END"
    )
    radio.on_text(make_packet("ping", packet_id=1))
    store.db.execute("DROP TRIGGER reject_update")
    radio.on_text(make_packet("!durum", packet_id=2))
    assert len(fake.sent) == 1
    clock[0] += 5
    radio.on_text(make_packet("pong", packet_id=3, from_id=OTHER_ID))
    assert [s["text"] for s in fake.sent] == ["alindi: ping", "alindi: pong"]
    assert FIELD_ID not in radio._last_reply


def test_blank_name_status_does_not_trigger_reply(tmp_path):
    radio, _, fake = make_radio(tmp_path, reply_cooldown=0)
    fake.long_name = "  \n  "
    radio.on_text(make_packet("!durum", packet_id=1))
    assert len(fake.sent) == 1
    radio.on_text(make_packet(fake.sent[0]["text"], packet_id=2, from_id=OTHER_ID))
    assert len(fake.sent) == 1


def test_radio_error_marks_failed_once_per_cooldown(tmp_path, monkeypatch):
    radio, store, fake = make_radio(tmp_path)
    monkeypatch.setattr(meshchat.time, "monotonic", lambda: 100.0)

    def offline(*args, **kwargs):
        raise OSError("radio offline")

    monkeypatch.setattr(fake, "sendData", offline)
    radio.on_text(make_packet("ping", packet_id=1))
    radio.on_text(make_packet("pong", packet_id=2))
    rows = store.since(0, 10)
    assert [row["status"] for row in rows if row["direction"] == "out"] == ["failed"]
    assert [row["text"] for row in rows if row["direction"] == "in"] == ["ping", "pong"]
