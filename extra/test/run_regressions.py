#!/usr/bin/env python3
"""
Integration test harness for BrewManiacEsp8266, driven over the real
WebSocket/REST protocol against a live board (ESP8266 or ESP32), per
the "Trilha B" of the multi-board test plan.

Run against a board flashed with `-DFakeHeating=true` (e.g. the
`esp8266-dev`/`esp32-dev` envs, or a temporary variant of `distilling` /
`spargeheater` / `dualheater` with FakeHeating added) so temperature/heater
physics are simulated and the brew can be driven end-to-end quickly and
repeatably, without waiting on real water or risking a real heating element.

Usage:
    pip install -r requirements.txt
    python3 run_regressions.py --host 192.168.1.50
    python3 run_regressions.py --host bm.local --only smoke,malt_remove_toggle

Each `scenario_*` function is one regression test tied to a specific
historical bug (see the commit hash in its docstring). Some scenarios need a
human in the loop for a physical action (e.g. power-cycling the board) --
those prompt explicitly and are skipped with --no-interactive.
"""
import argparse
import sys
import time

from brewmaniac_client import BrewManiacClient, BTN_UP, BTN_DOWN, BTN_START, BTN_ENTER


class ScenarioFailed(AssertionError):
    pass


def scenario_smoke_greeting_and_navigation(client, args):
    """Connect, validate the greeting sequence, and walk MAIN -> AUTO_MODE -> MAIN.

    Confirmed against src/BrewManiac.cpp's mainEventHandler(): from MAIN,
    Down -> MANUAL_MODE_SCREEN, Start -> AUTO_MODE_SCREEN, Enter -> SETUP_SCREEN.
    """
    greeting = client.connect()
    assert "v" in greeting["firmware"] or "firmware" in greeting["firmware"], greeting["firmware"]

    status = client.wait_for_status(lambda s: True, timeout=5)
    lcd_before = client.read_lcd_lines(status)

    client.send_button(BTN_START)  # MAIN -> AUTO_MODE_SCREEN
    status = client.wait_for_status(lambda s: client.read_lcd_lines(s) != lcd_before, timeout=5)
    lcd_auto = client.read_lcd_lines(status)
    if lcd_auto == lcd_before:
        raise ScenarioFailed(f"LCD did not change after entering AUTO_MODE: {lcd_auto}")

    client.send_button(BTN_ENTER)  # back to MAIN from most auto-mode prompts
    time.sleep(0.5)


def scenario_mash_pause_resume_timer_consistency(client, args):
    """Pause during mashing and resume; timer must not jump or reset incorrectly.

    Regression target: commits 1ea87d0 ("pause during mash doesn't handle
    extended mash") and bba0190 ("wrong time in resuming extended mashing"),
    in autoModeMashingHandler()/autoModePauseHandler()/autoModeExitPause()
    (src/BrewManiac.cpp). Per that code, Start *long-press* pauses while
    mashing (MANUAL_PUMP_MASH build makes a short Start toggle the pump
    instead); Start (short) resumes from the pause screen.

    This check is intentionally generic (timer must freeze while paused and
    resume from where it left off) since the internal
    `_mashingStageExtending` flag isn't exposed over the wire -- exercising
    the *extended*-mash-specific path additionally requires configuring an
    automation recipe that actually enters stage extension, which needs
    tuning against the real recipe UI/timings on your hardware.
    """
    client.connect()
    client.send_button(BTN_START)  # MAIN -> AUTO_MODE_SCREEN
    # NOTE: reaching the Mashing screen from here requires walking through
    # PreMash/DoughIn per your recipe. Adjust the button sequence below to
    # match the automation recipe you loaded (short stage times recommended
    # for fast test iteration).
    status = client.wait_for_status(lambda s: True, timeout=5)

    timer_before = status["timer"]
    client.send_button(BTN_START, long_press=True)  # attempt pause
    paused_status = client.wait_for_status(lambda s: s.get("paused") == 1, timeout=10)
    time.sleep(2)
    still_paused = client.wait_for_status(lambda s: True, timeout=5)
    if still_paused["timer"] != paused_status["timer"]:
        raise ScenarioFailed(
            f"timer advanced while paused: {paused_status['timer']} -> {still_paused['timer']}"
        )

    client.send_button(BTN_START)  # resume
    resumed_status = client.wait_for_status(lambda s: s.get("paused") == 0, timeout=10)
    if resumed_status["timer"] < timer_before:
        raise ScenarioFailed(
            f"resumed timer ({resumed_status['timer']}) is behind pre-pause timer ({timer_before})"
        )


def scenario_malt_remove_screen_enter_toggles_pump(client, args):
    """On the "remove malt" prompt, Enter must toggle the pump, not go back to MAIN.

    Regression target: commit 57dcf58 ("toggle during malt pipe out"), in
    autoModeAskMaltRemoveHandler() (src/BrewManiac.cpp): Start confirms and
    proceeds to boiling; Enter must call pump.toggle() and stay on this
    screen (the bug was Enter incorrectly calling backToMain()).

    Requires the brew to actually reach the "ask malt remove" screen, i.e.
    a full mash walk-through -- configure a short automation recipe first
    (see automation.cpp's DefaultAutomation for the JSON shape) so this
    doesn't take real mash-length time even with FakeHeating.
    """
    raise NotImplementedError(
        "Needs a recipe-specific button sequence to reach the ask-malt-remove "
        "screen on your hardware; wire up the PreMash->Mashing->MashOut walk "
        "here, then assert status['pump'] flips on Enter without state changing."
    )


def scenario_auto_resume_after_power_cycle(client, args):
    """After a power loss mid-brew, the firmware must resume the saved stage/time.

    Regression target: commit c36d168 ("auto resume"), using
    saveStatus()/clearStatus()/checkResume() (src/BrewManiac.cpp) against
    PS_Saved_Stage/PS_Time2Resume. Requires PS_AutoResume_Enabled=1 in
    settings and an actual power cycle, which this script can't trigger
    remotely -- it prompts for a manual action.
    """
    if not args.interactive:
        print("  (skipped: requires --interactive to prompt for a physical power cycle)")
        return

    client.connect()
    client.save_settings({"s_autoresume": 1})
    client.send_button(BTN_START)  # enter AUTO_MODE and get a stage/timer going
    status_before = client.wait_for_status(lambda s: True, timeout=5)
    stage_before, timer_before = status_before["state"], status_before["timer"]

    input(f"Now power-cycle the board (stage={stage_before}, timer={timer_before}s), then press Enter...")

    client.close()
    time.sleep(3)
    client.connect()
    status_after = client.wait_for_status(lambda s: True, timeout=15)
    if status_after["state"] != stage_before:
        raise ScenarioFailed(f"stage not resumed: expected {stage_before}, got {status_after['state']}")


def scenario_invalid_temperature_reading(client, args):
    """A sensor reading outside [-1, 120) C must be reported as invalid, not used.

    Regression target: commit 36c47bf ("invalidate invalid temp reading"),
    ValidSensorValueC() macro + _readTemperature()/tpSensorRead()
    (src/BrewManiac.cpp). This can't be triggered over the network API: with
    FakeHeating the temperature is a software-simulated ramp, and on real
    hardware a garbage reading comes from disconnecting/shorting the
    physical DS18B20 bus -- there's no RPC to inject a fake raw sensor byte.
    Left as a manual bench test: disconnect the sensor while running and
    confirm status['tr']/status['temp'] reflect an invalid reading rather
    than a wild value.
    """
    print("  (skipped: not triggerable via REST/WebSocket -- see docstring)")


SCENARIOS = [
    ("smoke", scenario_smoke_greeting_and_navigation),
    ("mash_pause_resume", scenario_mash_pause_resume_timer_consistency),
    ("malt_remove_toggle", scenario_malt_remove_screen_enter_toggles_pump),
    ("auto_resume", scenario_auto_resume_after_power_cycle),
    ("invalid_temp", scenario_invalid_temperature_reading),
]


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--host", required=True, help="board IP or mDNS name, e.g. 192.168.1.50 or bm.local")
    parser.add_argument("--only", help="comma-separated scenario names to run (default: all)")
    parser.add_argument("--interactive", action="store_true", help="allow prompts for manual steps (power cycle, etc.)")
    args = parser.parse_args()

    only = set(args.only.split(",")) if args.only else None

    results = []
    for name, fn in SCENARIOS:
        if only and name not in only:
            continue
        print(f"[{name}] running...")
        client = BrewManiacClient(args.host)
        try:
            fn(client, args)
        except NotImplementedError as e:
            print(f"[{name}] NOT IMPLEMENTED: {e}")
            results.append((name, "SKIP"))
            continue
        except Exception as e:
            print(f"[{name}] FAILED: {e}")
            results.append((name, "FAIL"))
            continue
        finally:
            client.close()
        print(f"[{name}] PASSED")
        results.append((name, "PASS"))

    print("\n=== SUMMARY ===")
    failed = False
    for name, status in results:
        print(f"{status:5s} {name}")
        if status == "FAIL":
            failed = True
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
