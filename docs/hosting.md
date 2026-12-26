# Hosting a HUSH server

## On your Windows PC

1. Install **Node.js 22 or newer** (the LTS installer from nodejs.org) if you haven't already.
2. Double-click **`host-server.bat`** in the game folder. The first time, it installs packages, prepares the models (several minutes) and builds the browser client. After that it starts in a few seconds.
3. Leave the window open while people play. **Ctrl+C** saves the world and stops. The world is kept in `save/`.

The first time the server starts, Windows asks whether to allow Node.js through the firewall. Click **Allow access** (tick *Private networks*; tick *Public* only if your PC's network is set to Public). If you missed that prompt, run `tools\host\open-firewall.ps1` from an administrator PowerShell.

Anyone else can run the same thing with `npm run host`, on any system.

### Who can join

- **People in your home** (same Wi-Fi or router): the window prints `friends on your network: http://192.168.x.x:3000`. They open that in a browser.
- **Friends elsewhere** have three choices:
  - **Port forwarding.** In your router's settings, forward **TCP port 3000** to your PC's local address (the `192.168.x.x` one). Then friends open `http://<your public IP>:3000`. Search "what is my IP" to find your public IP. It can change when the router restarts. This doesn't work if your internet provider puts you behind CGNAT (common on mobile and some fibre plans). Your router's status page then shows a WAN address that starts with `100.64` to `100.127`, or one that differs from "what is my IP".
  - **Tailscale** (free for up to 6 people). Everyone installs Tailscale and joins your network, then uses `http://<your Tailscale IP>:3000`. No router changes needed, and it works behind CGNAT.
  - **An always-on server** that doesn't need your PC switched on. See `docs/hosting-options.md` for prices.
- **Uploading takes most of your bandwidth.** During a big fight, each player receives up to about 200 KB/s from the server (measured with 8 players downtown). So 8 players need about 13 Mbit/s of upload. Check your plan's upload speed before inviting a crowd.

## Settings: `hush.config.json`

The launcher creates `hush.config.json` from `hush.config.example.json` the first time. Edit it in Notepad, then restart the server. Every field is optional:

| Setting | Default | What it does |
|---|---|---|
| `name` | `HUSH server` | Shown on the title screen and in server lists (40 characters) |
| `motd` | empty | A line under the name (200 characters) |
| `port` | `3000` | The TCP port. Forward this one on your router |
| `maxPlayers` | `16` | More people than this are turned away with "server full". Someone already playing can always reconnect |
| `password` | empty | When set, players must type it to join. Eight wrong guesses from one address lock that address out for a minute |
| `public` | `false` | `true` adds the server to the server list named in `registry` |
| `registry` | empty | A server list's address, for example `https://list.example.com` |
| `saveDir` | `save` | Where the world is saved |
| `seed` | from the save | The map seed for a new world |

Environment variables override the file: `PORT`, `SAVE_DIR`, `SEED`, `HUSH_NAME`, `HUSH_MOTD`, `HUSH_MAX_PLAYERS`, `HUSH_PASSWORD`, `HUSH_PUBLIC`, `HUSH_REGISTRY`, and `HUSH_CONFIG` (another settings file). A mistake in the file stops the server with a sentence naming the field.

## Joining

- **Browser:** the title screen has **Other servers**. You can type a friend's address (`203.0.113.7:3000`), save servers you like, and see the public list this server uses. Joining opens that server's own page. Each server keeps its own copy of your survivor, so nothing you have on one server is sent to another.
- **Windows game (Godot):** start it with `server=ws://203.0.113.7:3000/ws` after `--`. The browser's server list shows that line for every server. An in-game join screen is being prepared on the `claude/z1-godot-servers` branch (see the end of this page).

## A server list (registry)

`npm run registry` runs a small list on port 3100 (set `REGISTRY_PORT` to change it). It shows a page at `/` with every server and a Play link, and serves `GET /api/servers` for clients.

- A server with `"public": true` announces itself every 30 seconds. Before listing it, the list opens that server's `/info` **from the outside**, at the address the announcement came from. Nobody can list someone else's address, and the reply tells the host whether friends can reach them. The server window shows that reply: `listed on ...`, or `the list could not open http://.../info from the internet: forward TCP port 3000 ...`.
- Servers drop off 90 seconds after their last announcement, and straight away when they shut down properly. There are at most 5 servers per address.
- Private addresses (home networks, Tailscale, this machine) are refused unless the list runs with `ALLOW_PRIVATE=1`, which is for testing on your own network.
- Behind a hosting proxy (Fly.io, Render, nginx), set `TRUST_PROXY=1` so the list sees the real address. Only do that behind a proxy you control, because the address then comes from the `X-Forwarded-For` header.
- The list keeps everything in memory, and restarting it loses nothing that matters: servers announce themselves again within 30 seconds.

A list only helps if it runs somewhere always on. It needs almost nothing, so it can run beside the game server on the same machine.

## Docker

`docker compose up -d` builds and runs the game server on port 3000. The world is kept in the `hush-save` volume. Settings are environment variables in `docker-compose.yml`. `docker compose --profile list up -d` also runs a server list on port 3100. Building the image downloads the models, so the first build takes a while.

## HTTP contract (for clients and lists)

- `GET /info` on every game server, open to any website (CORS `*`): `{ game: "hush", protocol, version, name, motd, players, maxPlayers, locked, day, seed, registry }`. `maxPlayers` 0 means no cap. `protocol` goes up when an older client can no longer play.
- Join message: `{ t: "join", name, token, password? }`. A server that turns someone away closes the socket with code **4003** (missing or wrong password), **4004** (server full) or **4005** (too many wrong passwords, wait a minute), and the reason as text. Clients show the reason and don't retry on their own.
- Registry: `POST /api/announce {port, protocol}` gives `{listed, address}` or `{listed: false, why}` (status 422). `POST /api/leave {port}`. `GET /api/servers` gives `{ servers: [{ address, name, motd, players, maxPlayers, locked, protocol, version, day, seenS }] }`.

## Godot client

`godot/servers/server_list.gd` on the branch `claude/z1-godot-servers` (based on `claude/z1-godot-main`) does the same as the browser's server list: it parses addresses, keeps favourites in `user://servers.cfg`, reads `/info` and the public list, and joins through `Net.connect_to`. It isn't wired in. Three things are needed from the Godot owners:

1. **Lead (`core/net.gd`):** add `var password := ""` and send it in the join message when it isn't empty. Treat close codes 4003, 4004 and 4005 as final: emit `status("refused", {code, reason})` instead of retrying.
2. **Lead:** accept the new `godot/servers/` folder (or move it), and generate its `.uid` files.
3. **UI task:** a join screen that uses `ServerList` (signals `listed` and `info_ready`, methods `check`, `fetch_list`, `join`, `add_favourite`).
