# Operating the Link broker

[Signal Cult for VCV Rack](https://docs.signal-cult.works/) · [Internet MVP](../README.md)

## Access

Build with `cargo build --locked --release --no-default-features --bin sc-signal`. Leave PORT unset. A direct, TLS-terminating Caddy proxy must overwrite the peer header with `header_up X-SC-Peer {http.request.remote.host}` inside reverse_proxy. Set `SC_LOOPBACK_PROXY=1` on the loopback-only broker. An additional upstream load balancer would share one quota across clients and needs a separate trust review.

Use a root-owned /etc/sc-hosts directory (0750) and empty keys file (0640) with a dedicated reader group assigned to the broker. Set SC_HOST_KEYS to the absolute file path and remove SC_HOST_TOKEN. Legacy standalone deployments may still use SC_HOST_TOKEN alone. The server refuses ambiguous configuration. Rate limits apply to direct connections too. Each source IP gets eight simultaneous admissions and a burst of 15, with one more every two seconds. Users sharing a NAT share the allowance. The global 64-slot limit still applies.

Install sc-host as a root-owned executable. Run these commands in a private administrative session. Issue and rotate print a new random token once. Save it directly to the host's secure store. List only shows names.

```sh
sc-host issue studio
sc-host list
sc-host rotate studio
sc-host revoke studio
```

Only the host needs this token. Guests use the session key. Rotation and revocation invalidate future registrations and disconnect waiting hosts within approximately five seconds. The broker checks again before issuing ICE credentials. Existing peer connections and already issued TURN credentials have separate lifetimes. A host revocation does not disconnect those sessions.

## Operations

Run sc-watch every minute as a confined local service with journal and process visibility. It reads /proc, the WAN interface selected in /etc/sc-maintenance/interface, the daily update result and sha256sum records in /etc/sc-maintenance/checksums. It writes /var/lib/sc-watch/status and emits journal entries on state changes. Check the last run time as well as the status. A stale result over three minutes old requires investigation. Relay port counts estimate usage. Traffic includes other services on the same interface.

Run sc-updates daily with a dedicated identity and StateDirectory=sc-updates. Put expected GitHub release tags in /etc/sc-maintenance/pins.json as a mapping from repository to tag. Generate packages in that directory from the build environment with `cargo tree --locked --no-default-features --prefix none --edges normal,build --format "{p}"`. Only public crates are supported. The checker sends public dependency names and versions to OSV. It queries GitHub releases and records findings in /var/lib/sc-updates/result. Review failures, stale results and version differences.

For updates, inspect advisories and upstream provenance, update the lockfile or image digest, build and test in isolation, then save the previous binary, image reference and service configuration. If a separate TURN executable is mounted, replace it from the same pinned image and remove unneeded file capabilities. Recheck host rejection, successful pairing, relay authorization, private peer refusal and a two-way relay after deployment. Roll back on failure. Refresh pins, package inventory and checksums only after verification. Re-run both checks. No unattended binary or container replacement is performed by these tools.

## Optional WhatsApp notifications

Use an approved fixed WhatsApp Business template without parameters, for example “Signal Cult Link needs attention. Please check the server status.” Keep the template generic. Supply version, phone_id, recipient, template, language and token as JSON strings in a root-only file outside the repository. Use systemd LoadCredential with the name sender and a separate StateDirectory=sc-notify. Use the international recipient number with digits only.

Enable the notification timer only with recipient consent and a configured business sender. Test delivery and confirm receipt. The sender posts a fixed template to the official Graph API. It omits host identifiers, keys and diagnostic logs. Alerts are deduplicated until recovery and limited to one attempt per hour. API acceptance alone does not establish delivery. A host-local check cannot report complete loss of the machine or its network. Use an independent external monitor for those incidents.
