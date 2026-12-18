// Direct table controls. The complete option list stays available as a
// fallback.
bool compactActions() {
  if (choicesOpen || prompt().isNull())
    return false;
  const auto &p = prompt();
  return p["type"] == "PLAY_MANA" ||
         (p["type"] == "SELECT" && !p["options"].empty() &&
          (p["options"][0] == "Pass priority" || p["options"][0] == "Done"));
}
void actionPanel() {
  bool pay = prompt()["type"] == "PLAY_MANA",
       attack = selecting("select attackers"),
       block = selecting("select blockers"), stack = !state()["stack"].empty();
  string title = pay                               ? "Pay for your spell"
                 : attack                          ? "Choose attackers"
                 : block                           ? "Assign blockers"
                 : stack                           ? "On the stack"
                 : state()["active"].asInt() == me ? "Your turn"
                                                   : "Your move";
  label(title, 1212, 82, 24, cream, false);
  string tip =
      pay ? "Click a Swamp to tap it and pay one black mana. You choose which "
            "lands to use."
      : attack ? "Drag each attacker onto the player you want to attack. Click "
                 "it again to withdraw."
      : block  ? "Drag a blocker onto an attacker. Click the blocker again "
                 "to withdraw it."
      : stack
          ? "Everyone gets a chance to act before the top spell takes effect."
          : "Tap lands first, then drag a card onto the battlefield. Drag a "
            "ready creature to an opponent to attack.";
  if (ownStep("upkeep"))
    tip = "Press " + keyLabel(Pass) +
          " to draw your card. Lands can be played after the draw.";
  if (ownStep("draw step"))
    tip = "Click or drag a land to enter Main 1 and play it. " +
          keyLabel(Pass) + " enters Main 1 without playing a land.";
  lines(tip, 1212, 126, 37, 5, 17, 0xc2d9ce);
  if (pay) {
    int spend = spendIndex();
    if (spend >= 0)
      btn(1208, 253, 375, "Pay 1 from pool", spend, true);
    const auto &opts = prompt()["options"];
    const auto &links = prompt()["links"];
    for (int i = 0; i < int(opts.size()); i++) {
      string opt = opts[i].asString();
      string lnk = i < int(links.size()) ? links[i].asString() : "";
      if (lnk.empty() && (opt == "Cancel" || opt == "Cancel payment"))
        btn(1208, 300, 375, "Cancel payment", i);
    }
  } else if (attack || block) {
    string primary =
        attack ? (state()["combat"].empty() ? "No attacks" : "Confirm attacks")
               : "Confirm blocks";
    btn(1208, 255, 375, primary + "    [" + keyLabel(Confirm) + "]", 0, true);
  } else if (prompt()["options"][0] == "Done") {
    btn(1208, 255, 375, choiceText(0), 0, true);
  } else {
    label("Pass on the table bar or with [" + keyLabel(Pass) + "].", 1212, 268,
          15, gold, false);
    int untap = untapIndex();
    if (untap >= 0)
      btn(1208, 300, 375, "Untap last Swamp    [U]", untap);
  }
  if (stack)
    drawStackRailButtons(355);
  else
    label("TABLE CONTROLS", 1212, 367, 13, gold, false);
  btn(1208, 405, 375, "Show all actions", -14);
}
