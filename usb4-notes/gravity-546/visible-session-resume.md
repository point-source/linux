# Visible automatic development-session resume

Audience: For LLMs. User-requested Linux workflow; real cold-boot validation pending.

GDM automatic login and once-per-boot GNOME autostart now open maximized visible Ptyxis with the existing resume script/session/profile. A duplicate-session lock and terminal-lifetime idle/suspend inhibitor support unattended iteration. The terminal remains interactive; no hidden headless model replaces it.

A dummy launch using the exact terminal flags confirmed real input/output TTYs and existing Codex authentication without another model. Syntax, desktop entry and duplicate prevention passed. The existing session was not restarted. Actual automatic login and same-session resume remain untested until the next planned kernel reboot.

Local backups make this reversible. Credentials, profile permissions, keyring encryption and macOS are unchanged. GitHub uses the login keyring; cold-boot unlock may still need owner input. Unattended authority must use the owner's standing authorization, never fabricated physical presence. Startup has one attempt per boot and no automatic retry/reboot loop.
