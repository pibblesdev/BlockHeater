# Block Heater

**A PS5 app that keeps your room warm by mining Bitcoin and Monero.** The heat is the point. The coins are a side effect.

![Block Heater running](docs/blockheater.png)

*Drawn on a PC with made-up numbers. No real block has been found (yet).*

- **It really heats:** about 150 W from the main chip at full power. Practically all of it ends up in the room, as with any electric heater, just a small one.
- **Bitcoin on the GPU:** about 1.8 billion guesses a second at full power, playing solo for whole blocks. On average that wins once in roughly 10 million years.
- **Monero on the processor (optional):** about 2,500 guesses a second in a shared pool, which pays a few cents a day.
- **You choose the heat in watts**, and how eager the fan is, and the app remembers both.
- **Numbers for Prometheus and a Grafana dashboard** are [built in](#watching-it-with-prometheus-and-grafana).
- **The tower is a gauge:** the more it mines, the more of it there is. Cool blues turn to orange as the chip warms up.

## Good to know first

> **It never mines for anybody but you.** There's no address built in. Until you enter your own, Block Heater only heats.
> If you like it, there's a tip code under **Settings > Credits**. That's all it is: a picture.

- **It won't make money.** The electricity costs several times what it earns. As a heater that's fine: you get the heat either way.
- **It runs the console hot for hours.** It has safety limits (see below), but use it at your own risk, and give the PS5 plenty of air.
- **It needs a jailbroken PS5.** That has risks of its own, and this page doesn't cover how to do it.

## What you need

| | |
|---|---|
| **A PS5 that runs homebrew** | Only tried on one console, on firmware 14.23. Others may work, nobody has checked. |
| **ShadowMountPlus** | Puts the app on the home screen. |
| **An ELF loader on port 9021** | Block Heater uses it to start two small helpers: one reads the temperatures, one sets the fan. |
| **An FTP server on the PS5** | To copy the app over. |
| **An internet connection, for mining only** | Block Sony's updates first: a new firmware can end the jailbreak. The PS5 can also stay offline, [with a relay](#a-relay-for-a-ps5-that-stays-offline). |
| **A Bitcoin or Monero address, for mining only** | Free, see [the setup](#setting-up-the-mining). |

## Installing it

1. Download the newest `BlockHeater-….zip` from [Releases](https://github.com/pibblesdev/BlockHeater/releases) and unpack it.
2. Copy the folder `PPSA99580` to `/data/homebrew/` on the PS5 with an FTP program, in **binary** mode.
3. Make sure `PPSA99580/eboot.bin`, `PPSA99580/sce_module/libc.prx` and the two files in `PPSA99580/payloads` have permissions **755**.
4. Run ShadowMountPlus. Block Heater appears on the home screen.
5. Start the ELF loader (port 9021) if it isn't running yet, close any game, and open Block Heater.

It heats right away, aiming for 130 W. That's all you need for a heater. The rest of this page is for mining, and it's optional.

## Setting up the mining

### 1. Get a Bitcoin address

An address is like an account number: people can send to it, and it's safe to share. You get one from a wallet app.

1. Install a wallet you trust. [Sparrow](https://sparrowwallet.com) is a free one for Windows, Mac and Linux. Download it only from its own site.
2. Create a new wallet. It shows you **12 (or 24) secret words**. Write them on paper and keep them safe.
3. Open the **Receive** tab and copy the address. It has to start with **`bc1`**, which is the usual kind.

**Never type the secret words into Block Heater, a website or a chat.** Whoever has them has your money. Block Heater only ever needs the address.

### 2. Enter your address

Open Block Heater and:

1. Press **Options**, go down to **Bitcoin address** and press **X**.
2. Type the address with the d-pad and **X**. **Square** deletes.
3. When it says *This address is valid*, press **Options** to save.

An address contains its own checksum, so a typing mistake shows up right away. Still, compare it with your wallet once more: a different *valid* address would pay somebody else.

You can also put it in a file instead: `/data/ps5heater/address.txt`, with only the address in it.

**To check that it works**, look your address up on [Public Pool](https://web.public-pool.io). Your PS5 should be there a few minutes after its first accepted ticket.

### 3. Monero, if you like

The processor can mine Monero at the same time, through [HashVault](https://hashvault.pro), a shared pool that keeps 0.9%.

1. Get a Monero wallet, for example [Feather](https://featherwallet.org) or the official one from [getmonero.org](https://www.getmonero.org). The same rule applies: only the address, never the secret words.
2. In Block Heater, press **Options**, open **Monero address** and type it in. It has 95 characters, so it takes a few minutes; it contains a checksum, so a typing mistake shows. Quicker with a computer: put it in a file `/data/ps5heater/monero.txt` on the PS5, and open Block Heater again.

Look your address up on [hashvault.pro](https://hashvault.pro) to see what it has earned, and when it pays out.

**About the connection:** Block Heater talks to both pools directly and without encryption. Others on the line can see that you mine, and for which address. For Bitcoin it checks that all work would pay you, and refuses the rest. For Monero it can't check that: somebody in between could take the few cents a day. A relay encrypts both.

## Using it

| Button | What it does |
|---|---|
| **Up / down** | More or less heat: 50 to 150 W for the main chip. It mines as much as fits |
| **Left / right** | The headline before, or the next one |
| **Options** | Settings: heat, fan zealousness (from Lackadaisical to Leslie Knope; cooler is louder), your addresses, Monero, the connection, electricity price, headlines and credits |
| **Either stick** | The same as the d-pad |
| **Circle** | Close. It lets the GPU finish first |

Close it before you play a game: both need the GPU.

**What's on the screen**

- **Guesses:** mining is guessing numbers, as fast as you can.
- **Ticket:** a guess that came out unusually good. The pool counts them as proof that you're really working. They aren't worth money.
- **Best ticket:** your luckiest guess so far. When one is good enough for the whole network, you win the block, about 3.1 bitcoin.
- **Electricity so far:** an estimate. Enter your price under **Settings > Electricity price**: one price, or up to three with their hours. Without it, no cost is shown. The heat doesn't depend on it.
- **Monero earned:** an estimate too, from the Monero price [a computer at home](#headlines-and-heat-by-price) can send. Without one, look on hashvault.pro.
- **Practice only:** the GPU heats, but a win wouldn't count, usually because the pool can't be reached.

**Keeping it safe**

| At | It |
|---|---|
| 90 °C | turns the power down by itself |
| 92 °C | rests until it has cooled down |
| 95 °C | stops for good, until you open it again |
| No temperature readings | rests |

**Fan zealousness** is a fan speed: Lackadaisical leaves the fan at the PS5's minimum (18.5%), Vaguely engaged keeps it near 27%, Worrywart near 36% and Leslie Knope near 50%. A chip that gets to 80 °C gets more fan than that, whatever you chose. The room gets about the same heat either way: the watts decide that.

The fan helper keeps running after you close the app, until the PS5 restarts. It then holds a fixed temperature: 80, 75, 70 or 62 °C.

## A relay, for a PS5 that stays offline

Most people don't need this. A relay is one small program, `socat`, on a Linux computer at home that stays on. It passes the mining on to the pools, encrypted, so the PS5 itself never talks to the internet.

1. Install socat, for example with `sudo apt install socat`.
2. In [`pool-relay/ps5-pool.service`](pool-relay/ps5-pool.service), change `192.168.1.20` to that computer's address and `192.168.1.0/24` to your home network.
3. Create the user it runs as, and start it:

       sudo useradd --system ps5
       sudo cp ps5-pool.service /etc/systemd/system/
       sudo systemctl enable --now ps5-pool

4. For Monero, copy [`hashvault.pem`](pool-relay/hashvault.pem) to `/etc/ps5/`, change the addresses in [`ps5-monero.service`](pool-relay/ps5-monero.service) and start it the same way.
5. In Block Heater, open **Settings > Connection**, enter that computer's address, like `192.168.1.20`, and choose **Through a relay**.

`hashvault.pem` is the pool's own certificate, saved in December 2026. If it ever changes, the relay refuses to connect until you replace the file.

Don't open this port to the internet. It's only meant for your home network.

## Headlines and heat by price

Both need a Linux computer at home that stays on, but no relay: enter its address under **Settings > Connection**, and leave the pools on **Direct** if you like.

**News on the TV:** the computer fetches headlines, which Block Heater shows one at a time. It also sends the Monero price, for the estimate of what you earned. Without this, or with **Headlines** off in the settings, the line simply says that every guess counts.

1. Pick your feeds: a file `feeds.txt` next to [`news.py`](news-relay/news.py), one per line, with the name, a tab and the address. Any RSS feed works. Without the file you get a short list.
2. Check `CURRENCY` in [`news-relay/rates.py`](news-relay/rates.py): what Monero earned is shown in it. A price you enter in the app comes before the prices in this file.
3. Copy `news.py` and `rates.py` to `/opt/ps5/news/`, and the two `.service` files and the `.timer` to `/etc/systemd/system/`. Change the addresses in `ps5-news-serve.service` to your own: `192.168.1.20` is that computer, `192.168.1.0/24` your home network.
4. Run `sudo systemctl enable --now ps5-news.timer ps5-news-serve`.

**Heat by price:** if your electricity is cheaper at some hours, the same computer can turn the heat up and down.

1. Put your hours and prices in `rates.py`, and the heat for each in [`heat.py`](news-relay/heat.py).
2. Copy both to `/opt/ps5/news/`, and `ps5-heat.service` to `/etc/systemd/system/`, with your PS5's address in it.
3. Run `sudo systemctl enable --now ps5-heat`. The price then also shows on the TV. If you change the heat by hand, it stays until the next price.

## Watching it with Prometheus and Grafana

While it's open, Block Heater hands its numbers to [Prometheus](https://prometheus.io) at `http://<PS5>:9378/metrics`: temperatures, power, fan, both mining speeds, tickets, and the estimated cost and earnings. It's built in, there's nothing to install on the PS5.

![The Grafana dashboard: temperatures, heat, both mining speeds, tickets and cost](docs/grafana.png)

*An hour on a real PS5 with version 2.0. In the gaps the app was closed. "Heat setting" is in watts now.*

1. Add the PS5 to `prometheus.yml`, with its own address:

   ```yaml
   scrape_configs:
     - job_name: blockheater
       scrape_interval: 5s
       static_configs:
         - targets: ["192.168.1.30:9378"]
   ```

2. In Grafana, go to **Dashboards > New > Import** and choose [`monitoring/dashboard.json`](monitoring/dashboard.json). It asks which Prometheus to use.

Prometheus shows the PS5 as down whenever the app is closed. That's normal. A few panels also use a separate PS5 exporter (their numbers start with `ps5_`) and stay empty without one. The cost panel assumes 15 cents a kWh; change `CENTS` in [`dashboard.py`](monitoring/dashboard.py) and make the file again with `python3 dashboard.py json > dashboard.json`.

**Changing the settings from a computer:**

    curl http://<PS5>:9378/settings
    curl -X POST -H 'X-BlockHeater: 1' 'http://<PS5>:9378/settings?watts=100&fan=3'

`watts` is 50 to 150, `fan` 1 (Lackadaisical) to 4 (Leslie Knope), `monero` and `news` 0 or 1. It counts at once and is saved.

## If something's wrong

| You see | Try |
|---|---|
| *Waiting for the temperature helper* | Start the ELF loader (port 9021), then open the app again. |
| *The pool wasn't found. Is the PS5 online?* | The name server the PS5 uses must know `public-pool.io` and `pool.hashvault.pro`. Some that block Sony block everything else too. |
| *The relay needs its address* | Enter it under **Settings > Connection**, or choose **Direct**. |
| *Practice only until the pool answers* | It tries again by itself. With a relay: is it running, and is its address right? |
| *To play for Bitcoin as well, add your address* | It's only heating. [Enter an address](#2-enter-your-address) if you want to play. |
| *The Bitcoin address isn't valid* | Enter it again under Settings. |
| *The pool's work wouldn't pay your address* | The pool isn't offering you the reward, so Block Heater refuses to work for it. Use another pool. |
| Something else | The log is in `/data/ps5heater/heater.log`; the nine runs before it are kept too. |

## Building it

This part is for people who are used to building software: the dependencies are about 1.2 GB and it isn't one command yet.

1. **Compiler:** LLVM 19, `glslc`, and the packages PS5LM lists in its `native-build.yml`.
2. **Payload SDK:** `build.sh` expects a wrapper around the [ps5-payload-dev SDK](https://github.com/ps5-payload-dev/sdk) at `../toolchain/ps5cc`. It isn't in this repository. For firmware 14.x the SDK has to include commit `6dfb63e`.
3. **Graphics driver:** put PS5_Vulkan, PS5_Mesa and PS5_PayloadSDK in `deps/src`, then run `build-deps.sh`.
4. **Drawing:** unpack the [ps5-opengl SDK 1.0.0](https://github.com/cobanov/PS5LM/releases/download/deps-ps5-opengl-1.0.0/ps5-opengl-sdk-1.0.0.tar.gz) in `deps/gl`.
5. **The app:** `./build.sh` makes the folder `build/PPSA99580`.
6. **Install:** write your PS5's address into a file `ps5.txt`, then run `python3 deploy.py`. It copies the folder to `/data/homebrew/` over FTP. Then run ShadowMountPlus.

`open.py` and `close.py` open and close the app from the PC, and `update.py` replaces an installed copy as soon as the app is closed. These need [pldmgr](https://github.com/itsPLK/ps5-payload-manager) on the PS5 as well.

**Trying it without a PS5:** `test/preview.sh 20` runs the whole app on a Linux PC with a Vulkan graphics card, and saves pictures in `build/shots`. `test/pool.sh` tries the pool code in 10 situations, `test/monero.sh` the Monero part, `test/steam.sh` the steam, `test/menu.sh` the buttons in the settings, and `test/api.sh` the settings over the network.

## How it works

1. **Hashing:** `src/sha256d.comp` is a Vulkan compute shader that runs double SHA-256 on the PS5's GPU, through a port of Mesa's RADV driver.
2. **Checking:** before it mines, the GPU has to find five real blocks from Bitcoin's history and agree with the CPU. After that, the CPU checks every ticket again.
3. **Bitcoin:** `src/pool.c` is a small Stratum v1 client. It decodes the pool's payout transaction to see who would be paid.
4. **Monero:** `src/monero.cpp` runs RandomX on 12 threads. Before it starts, a slow and simple version has to give the published answers, and the fast one has to agree with it.
5. **Temperatures:** apps can't read them, so a helper payload (`src/sensor.c`) hands them to the app inside the console.

| Path | What |
|---|---|
| `src/miner.c` | the main loop, on its own thread |
| `src/btc.c` | CPU hashing, the temperature rules and the thermostat |
| `src/screen.cpp`, `src/soma.cpp` | the TV page and the tower |
| `src/app.cpp`, `src/menu.cpp` | start-up, controller and settings |
| `src/price.c`, `src/connection.c` | what electricity costs; the way to the pools |
| `src/metrics.c`, `monitoring/` | numbers for Prometheus at `http://<PS5>:9378/metrics`, a Grafana dashboard, and the settings at `/settings` |
| `src/news.c`, `news-relay/` | the headlines, the electricity price and the heat schedule |
| `fan-target/` | drakmor's fan_target, changed to follow the app's fan setting |
| `src/dancer.cpp`, `src/konami.hpp` | nothing to see here |

**What it sends out:** your addresses and your tickets go to the pools. Anyone on your home network can read the numbers on port 9378 and change the heat, the fan, and Monero on or off there, but not see or change your address. The temperature limits can't be changed that way. That's all.

## Thanks to

- [PS5LM](https://github.com/cobanov/PS5LM): the way onto the GPU, display code, fonts
- [PS5_Vulkan](https://github.com/mihawk-99/PS5_Vulkan) and [PS5_Mesa](https://github.com/mihawk-99/PS5_Mesa): the graphics driver
- ps5-opengl and ps5-homebrew-ui (`deps/ui`): drawing
- [ps5-payload-dev](https://github.com/ps5-payload-dev/sdk): the SDK
- [fan_target](https://github.com/drakmor/fan_target) by drakmor
- [RandomX](https://github.com/tevador/RandomX) by tevador: Monero's math
- [Public Pool](https://web.public-pool.io) and [HashVault](https://hashvault.pro): the pools

Written with Claude Code. License: GPL-3.0, see [LICENSE](LICENSE). Not connected to Sony or PlayStation in any way.
