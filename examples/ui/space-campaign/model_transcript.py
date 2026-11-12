"""Readable trusted-observer transcript for a headless model session."""

import json


SYSTEMS = {1: "Aster", 2: "Kestrel", 3: "Vey"}
ZONES = {1: "inner", 2: "patrol", 3: "outer"}
DAMAGE = {0: "ready", 1: "damaged", 2: "disabled", 3: "destroyed"}


def one_line(value):
    return str(value).replace("\r", "\\r").replace("\n", "\\n")


class ModelTranscript:
    def __init__(self, sink):
        self.sink = sink
        self.order_status = {}
        self.hq_order_status = {}
        self.report_ids = set()

    def line(self, value=""):
        print(value, file=self.sink, flush=True)

    def start(self, config, briefing, witness, opening_orders):
        self.line("The First Prospect — witnessed model session")
        self.line("Union player: fixed opening orders; League commander and selected captains: configured models")
        self.line("Model tiers: " + ", ".join(
            f"{role}={tier['provider']}/{tier.get('model', 'deterministic')}"
            for role, tier in config["roles"].items()))
        self.line("Referee sections contain hidden truth and are never role input.")
        for target, order in opening_orders:
            self.line(f"Union opening order to ship {target}: {one_line(order)}")
        self.line()
        self.line("=== Tick 0: opening position ===")
        self.briefing(briefing)
        self.witness(witness)

    def tick(self, tick, chosen, results, briefing, witness):
        self.line()
        self.line(f"=== Tick {tick} (day {tick / 4:g}) ===")
        if chosen:
            self.line("Model decisions (each input is that role's projection):")
        else:
            self.line("Model decisions: none; ship policy is deterministic this tick.")
        for (effect, tier, _), result in zip(chosen, results):
            role = effect["role"] + (f" {effect['ship']}" if effect.get("ship") else "")
            self.line(f"  {role}; ticket {effect['ticket']}; trigger {one_line(effect['trigger'])}; "
                      f"{tier['provider']}/{tier['model']}")
            self.line("    Input: " + json.dumps(effect["input"], sort_keys=True, ensure_ascii=False))
            if result.get("raw"):
                self.line("    Response: " + one_line(result["raw"]))
            if result.get("proposal"):
                self.line("    Proposal: " + json.dumps(result["proposal"], sort_keys=True, ensure_ascii=False))
            accepted = result.get("accepted")
            if result.get("status") != "ok":
                status = "cancelled after model failure"
            else:
                status = "accepted" if accepted == 1 else "no order" if accepted == 0 else "refused"
            self.line("    Referee admission: " + status)
            if result.get("error"):
                self.line("    Model issue: " + one_line(result["error"]))
        self.briefing(briefing)
        self.witness(witness)

    def briefing(self, briefing):
        self.line("Union HQ (received information only):")
        ships = briefing.get("ships", [])
        if ships:
            self.line("  Last known ship positions: " + "; ".join(
                f"{ship['id']} {SYSTEMS.get(ship['system'], ship['system'])}/"
                f"{ZONES.get(ship['zone'], ship['zone'])} observed t{ship['observed_tick']}"
                for ship in ships))
        for order in briefing.get("sent_orders", []):
            if self.hq_order_status.get(order["id"]) == order["status"]:
                continue
            self.hq_order_status[order["id"]] = order["status"]
            self.line(f"  Sent order #{order['id']} to {order['target']}: {order['status']} "
                      f"(sent t{order['sent_tick']})")
        new_reports = [report for report in briefing.get("received_reports", [])
                       if report["id"] not in self.report_ids]
        for report in new_reports:
            self.report_ids.add(report["id"])
            position = (f"{SYSTEMS.get(report['system'], report['system'])}/"
                        f"{ZONES.get(report['zone'], report['zone'])}")
            self.line(f"  Received report #{report['id']} from {report['from']} about "
                      f"{report['subject']} at {position}: {one_line(report['text'])} "
                      f"(observed t{report['observed_tick']}, "
                      f"sent t{report['dispatched_tick']}, received t{report['received_tick']})")
        if not new_reports:
            self.line("  New reports: none")

    def witness(self, witness):
        truth = witness["truth"]
        self.line(f"Referee (full state after t{truth['tick']}; observer only): "
                  f"monitor assembly {truth['assembly']}/8; active {truth['active']}")
        for ship in truth["ships"]:
            position = (f"{SYSTEMS.get(ship['system'], ship['system'])}/"
                        f"{ZONES.get(ship['zone'], ship['zone'])}")
            if ship["jump_left"]:
                position += f"; jump {ship['jump_left']} tick(s) left"
            self.line(f"  {ship['id']} ({ship['name']}): {position}; fuel {ship['fuel']}; "
                      f"ammo {ship['ammo']}; damage {ship['damage']} "
                      f"({DAMAGE.get(ship['damage'], 'unknown')})")
        for decision in witness.get("decisions", []):
            self.line(f"  Decision {decision['ship']} [{decision['origin']}]: "
                      f"{decision['course']}/{decision['posture']} — {one_line(decision['reason'])}")
        for order in witness.get("orders", []):
            key = (order["side"], order["id"])
            if self.order_status.get(key) == order["status"]:
                continue
            self.order_status[key] = order["status"]
            side = "Union" if order["side"] == 1 else "League"
            self.line(f"  Order {side} #{order['id']} to {order['target']}: {order['status']} "
                      f"(sent t{order['sent_tick']}) — {one_line(order['text'])}")
        for event in witness.get("service", []):
            self.line(f"  Service S{event['id']} t{event['tick']} {event['kind']} "
                      f"{event['ship'] or 'HQ'}: {one_line(event['text'])}")

    def end(self, result):
        self.line()
        self.line(f"End t{result['tick']}: {result['outcome'] or 'unfinished'}; "
                  f"model requests {result['requested']}, admitted {result['admitted']}, "
                  f"failed {result['failed']}; deterministic decisions "
                  f"{result['baseline']}, fallbacks {result['fallback']}")
