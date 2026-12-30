# Four-team PUG server

Use the [four-team PUG preset](../st-pug-default.cfg) with the Saber Trials 1.20 dedicated server. Put it in the server’s SaberTrials directory. Keep your host settings in your existing server.cfg and replace its final map command with:

```cfg
exec st-pug-default.cfg
```

The preset starts on Tatooine City. The queue balances up to eight players on each of Red, Blue, Green and Yellow. Spectators share the 32 slots. Join from **Pause → PUG Queue → Join Queue** or use `pug join`.

The match is sabers only, with 31 frags or 15 minutes per map, 30 snapshots per second, and a 90,000 bytes-per-second client rate. Bots, medpac pickups and shield pickups are disabled. The host controls spawn shields and regeneration separately.

A passed map, next-map, restart, game-type or Force-mode vote takes effect immediately. Changing the game type or Force mode ends the current round. Set `st_voteImmediate 0` to return those two votes to the round boundary.
