# Private two-player weather test

Regular beta players can open **Setup → Network → Shared weather → Find players** in the game. On Base JKA and JA+, connect Discord in-game. Saber Trials servers also support guests.

The following steps are for operators testing the older invitation-file method with a client that includes its importer. One operator runs this kit for the two testers.

## Start the pair

1. On the operator’s machine, extract this kit and double-click **Start-PrivateWeatherPair.cmd**. The operator needs Python 3.10 or later and OpenSSL. Git for Windows includes a compatible OpenSSL executable.
2. Enter two distinct account display names. For a direct private LAN or VPN connection, enter the operator’s address and the invited friend’s address on that network. The forwarding listener admits only the specified friend address on TCP 18444. If Windows prompts for a firewall choice, use the intended private network. Reachability across separate homes requires an existing private VPN or an authorized SSH route.
3. The terminal shows a file path for each tester and a public CA fingerprint. Send each tester **only their own** `player-N.private.json` through a trusted private channel. Send the fingerprint separately for comparison.
4. Keep the terminal open during the match. Ctrl+C ends the pair, invalidates its sign-ins and removes the operator’s temporary files. The default session lasts four hours.

Operators can also run `python private_pair.py "Pilot" "Scout" --lan-host 192.168.1.20 --friend-ip 192.168.1.31`. Substitute the two real private addresses. Use `--hours 1` for a one-hour test. The operator kit binds the account service to loopback. Direct private forwarding passes the friend’s original TLS session to that service.

## Enroll each tester

1. Each tester opens **Import Weather Invitation.exe** in their regular SaberTrials folder, selects their own invitation and checks the certificate fingerprint with the organizer. The importer saves the invitation for that Windows user.
2. Start the regular Saber Trials 1.21 beta. Join the same Base JKA or JA+ server and select **Find players**. The client contacts the organizer over the agreed private connection only while participating in the test.

## Use an existing SSH route

If the testers already have trusted SSH access, choose **No** for direct private LAN or VPN forwarding when starting the pair. The remote tester runs the following command before choosing **Find players** and keeps the SSH window open. Substitute their authorized login and operator host, and verify the SSH host key with the operator.

```powershell
ssh -N -o ExitOnForwardFailure=yes -L 127.0.0.1:18443:127.0.0.1:18443 username@private-host
```

## Play together

1. Both players join the same map on the same server with Rend2 or Vulkan active.
2. The player controlling conditions selects Client weather and applies their settings. Both open Setup → Network → Shared weather and select **Find players**.
3. Select the other player’s in-game name. The picker also shows their test account name when it differs. Choose **Request** to follow their weather or **Invite** to offer yours. The other player chooses **Accept** or **Decline**.
4. **Leave** ends participation. Leaving the map also closes that player’s session.

The service receives an opaque lobby fingerprint, claimed slot, consent action and weather through the authenticated connection. Ambiguous slot claims are hidden. It accepts only the two disposable accounts provided by this operator session.
