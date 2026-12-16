# A stand-in for a test of tools\run_tests.ps1 in its self-tests (RUN_TESTS_FAKE_GAME): it notes which game copy it was given
# (NAV_PID) in stub_seen.txt of the run's folder, and passes. No game, no pad.
Add-Content "$env:RUN_TESTS_DIR\stub_seen.txt" "$env:NAV_PID"
"stub: given copy $env:NAV_PID"
exit 0
