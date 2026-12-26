# Always-on hosting for HUSH: options and prices

Prices are as each provider's own page showed them on **26 December 2026** unless another date is given (a few pages could only be read as stored copies). They exclude VAT. Check the page again before buying, because several providers changed prices in 2026. Nothing has been signed up for or bought.

## What the server needs (measured)

- **CPU:** about 1 ms per 50 ms tick when nobody is fighting. With 8 players firing downtown and over 4,000 zombies chasing, it uses about 10 ms per tick, roughly a fifth of one core. **1 to 2 vCPUs is plenty.**
- **Memory:** 160 MB idle, 260 MB in that 8-player fight. **1 GB of RAM is comfortable.**
- **Disk:** the save is a few MB and is written every minute, so the host needs a **persistent disk**. A few GB is enough.
- **Bandwidth out:** up to about 150 to 200 KB/s per player in a big fight. Eight players for 20 hours of heavy play a month comes to roughly **80 to 100 GB**. Plans with a small allowance (1 to 5 GB) are not usable.
- **Network:** one TCP port, or wss through the provider's HTTPS proxy. Players are mostly near Jordan, so a Middle East or Frankfurt region is best.

## Options

| Option | Plan that fits | Price a month | Nearest region | Notes |
|---|---|---|---|---|
| **Your own PC** | what you have | free | your home | Needs the PC on, enough upload (about 13 Mbit/s for 8 players) and port forwarding or Tailscale (below) |
| **Oracle Cloud Always Free** | Ampere A1 Arm, up to 2 OCPU / 12 GB, 200 GB disk, 10 TB out | **$0** | Jeddah, Riyadh, Dubai, Abu Dhabi, Jerusalem | Closest and free. A card is needed to check identity (a temporary hold is possible). Oracle reclaims a free VM that is idle for 7 days, and HUSH idles at about 5% memory, so a quiet week could lose the VM (the save would need a backup). Free VMs must be in your home region, and capacity in the Middle East regions wasn't confirmed |
| **Hetzner Cloud CX23** (x86) | 2 vCPU / 4 GB / 40 GB / 20 TB traffic | **€5.99** incl. IPv4 | Germany, Finland | Best paid value. Hetzner raised prices twice in 2026. When the page was read, every plan's Create button said "currently unavailable", which may be temporary. Arm CAX11 is €6.49 |
| **DigitalOcean Basic** | 1 vCPU / 1 GiB / 25 GiB / 1,000 GiB transfer | **$6** | Frankfurt, Amsterdam, London | Simple. Price from a stored copy of the page dated 25 Dec 2025, so check it |
| **AWS Lightsail** | 2 vCPU / 1 GB / 40 GB / 2 TB | **$7** | Frankfurt | Lightsail has no Bahrain or UAE region |
| **Fly.io** | shared-cpu-1x, 1 GB, plus a 1 GB volume and egress | about **$7 to $11** | Frankfurt | $6.70 for the machine (US price, other regions may cost more), $0.15/GB for the volume, $2 for a dedicated IPv4, $0.02/GB egress (about $2 for 100 GB). No free allowance for new accounts. wss through their proxy works |
| **Railway Hobby** | usage based | about **$25** for one busy core | Amsterdam | $5 minimum, then about $20 per vCPU and $10 per GB of RAM a month. Expensive for a game that runs all the time |
| **Render** | 512 MB | $7 plus disk ($0.25/GB) | not stated | Only 5 GB of bandwidth included, then $0.15/GB. The free tier sleeps after 15 minutes and has no disk. Not suitable |
| **Google Cloud free e2-micro** | 1 GB RAM | $0 | US only | 1 GB of egress a month. Not suitable |

## Playing from your own PC without opening your router

| Tool | Cost | How friends connect | Catch |
|---|---|---|---|
| **Tailscale** | free for up to 6 users | everyone installs Tailscale, then `http://<your Tailscale IP>:3000` | each friend installs an app. Tailscale Funnel needs no app on their side, but its ports are 443, 8443 or 10000 only, and its bandwidth limits aren't published |
| **playit.gg** | free; generic TCP reportedly needs Premium (about $3) | an address playit gives you | its own pricing page shows no limits, and the $3 comes from a competitor's review, so it is unverified |
| **Cloudflare Tunnel** | free | a `trycloudflare.com` address, or your own domain | quick tunnels are for testing, with no uptime guarantee. A lasting one needs a domain on Cloudflare |
| **ngrok** | free 1 GB/month, $10 for 5 GB | an ngrok address | far too little data for this game |

## The server list (registry)

The list uses almost no CPU or memory. The simplest choice is to **run it on the same machine as the game server** (`npm run registry`, or `docker compose --profile list up -d`) at no extra cost. Free hosts are weak fits. Render's free tier sleeps and forgets the list (servers re-announce within 30 seconds, but the first visitor waits about a minute). Deno Deploy shuts idle apps down and is being retired in April 2027. Cloudflare Workers would need the list rewritten around Durable Objects.

## Summary

- **Free and closest:** Oracle Always Free in Jeddah or Dubai, if the card check is acceptable and you keep a backup of the save in case Oracle reclaims an idle VM.
- **Cheap and dependable:** Hetzner CX23 at €5.99 a month in Germany, with the server list on the same machine. DigitalOcean or Lightsail in Frankfurt for $6 to $7 if Hetzner is still showing "unavailable".
- **No monthly cost, no new account:** your own PC with port forwarding, or Tailscale for a small group.

## Sources (read 26 December 2026 unless noted)

hetzner.com/cloud/cost-optimized; cloudtally.eu (Hetzner 2026 price history); docs.oracle.com Always Free resources and regions pages, oracle.com/cloud/free; digitalocean.com/pricing/droplets (stored copy, 25 Dec 2025); aws.amazon.com/lightsail/pricing and the Lightsail regions page; docs.fly.io/about/pricing and regions (stored copy, 27 Oct 2026); railway.com/pricing; render.com/pricing; Google Cloud free features page; tailscale.com/pricing; ngrok pricing and docs; Cloudflare Tunnel docs (stored copy, Sept 2026); portwarp.com review of playit.gg (25 Aug 2026); developers.cloudflare.com/workers/platform/pricing; deno.com/deploy/pricing.
