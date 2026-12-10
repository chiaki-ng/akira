<h1 align="center">Akira</h1>

<p align="center">
  <a href="https://discord.gg/tAMbRuwXDH"><img src="https://img.shields.io/badge/dynamic/json?url=https%3A%2F%2Fdiscord.com%2Fapi%2Fv10%2Finvites%2FtAMbRuwXDH%3Fwith_counts%3Dtrue&query=%24.approximate_member_count&label=chiaki-ng%20discord&logo=discord&color=5865F2" alt="chiaki-ng discord"></a>
</p>

<p align="center">
  Akira is a homebrew PlayStation Remote Play client for the Nintendo Switch and Switch 2, built on chiaki-ng's core.
</p>

<table align="center">
  <tr>
    <th><img src="readme/switch1-logo.png" width="300" alt="Nintendo Switch"></th>
    <th><img src="readme/switch2-logo.png" width="300" alt="Nintendo Switch 2"></th>
  </tr>
  <tr>
    <td align="center"><a href="https://github.com/chiaki-ng/akira">chiaki-ng/akira</a></td>
    <td align="center"><a href="https://github.com/chiaki-ng/akira-ounce">chiaki-ng/akira-ounce</a></td>
  </tr>
  <tr>
    <td align="center"><a href="https://github.com/chiaki-ng/akira/releases/latest"><img src="https://img.shields.io/github/v/release/chiaki-ng/akira?label=latest&color=e60012" alt="Switch 1 latest release"></a></td>
    <td align="center"><a href="https://github.com/chiaki-ng/akira-ounce/releases/latest"><img src="https://img.shields.io/github/v/release/chiaki-ng/akira-ounce?label=latest&color=e60012" alt="Switch 2 latest release"></a></td>
  </tr>
  <tr>
    <td align="center"><img src="https://img.shields.io/badge/HOS-23.1.0-green" alt="HOS"> <img src="https://img.shields.io/badge/Atmosphere-1.12.1-cyan" alt="Atmosphere"></td>
    <td align="center"><img src="https://img.shields.io/badge/kaiHEN-20261201.1-green" alt="kaiHEN"></td>
  </tr>
</table>

> [!CAUTION]  
> **Use the right `akira.nro` for your console.** Download the Switch 1 build from chiaki-ng/akira and the Switch 2 build from chiaki-ng/akira-ounce. The two builds are not interchangeable, and running the wrong one will crash your console.

## Maintainers

<table align="center">
  <tr>
    <td align="center" width="140">
      <a href="https://github.com/xlanor"><img src="https://github.com/xlanor.png?size=160" width="80" alt="xlanor's GitHub avatar"><br><b>xlanor</b></a>
    </td>
    <td align="center" width="140">
      <a href="https://github.com/kelvin8906"><img src="https://github.com/kelvin8906.png?size=160" width="80" alt="kkwong's GitHub avatar"><br><b>kkwong</b></a><br><sub>kelvin8906 on GitHub</sub>
    </td>
  </tr>
</table>

## Disclaimer ⚠️

> [!WARNING]  
> **This is an unofficial project that is not endorsed or certified by Sony Interactive Entertainment LLC.**

> [!WARNING]  
> **Switch 2 only:** Please do NOT use this on your Switch 2 UNLESS you are able to accept any of the risks and/or disclaimers that the ouncebrew project has mentioned. Switch 2 CFW is in its infancy.

> [!WARNING]  
> **You MUST own a PS4/5 to use this.**

This project is free and open-source, and licensed under the same license as the core library it uses, chiaki-ng.

<p align="center" width="100%">
  <img src="readme/akira-light-dark.png" width="98%" alt="Akira home screen split down the middle into the light and dark themes, with a PS5 console card, the recently played rail, and the IP, DNS and PSN reachability details">
</p>

<p align="center" width="100%">
  <img src="readme/akira-ingame-diagnostics.png" width="49%" alt="Akira streaming Grand Theft Auto VI with the full diagnostics overlay showing network, assembly, decode, render and display stats">
  <img src="readme/akira-loading.png" width="49%" alt="Starting a stream of Grand Theft Auto VI over the game's key art">
</p>

<p align="center" width="100%">
  <img src="readme/akira-button-mapping.png" width="49%" alt="Button mapping settings with every PlayStation button labelled around a DualSense diagram">
  <img src="readme/akira-trophies.png" width="49%" alt="Trophy overview with the account trophy level, grade totals and per-game progress">
</p>

## Read the documentation

Please read the docs at [chiaki-ng.github.io/akira](https://chiaki-ng.github.io/akira)

## Issues

Akira is a personal project developed for myself primarily as the main user. Please don't come in and treat me like your personal slave, because I'm getting very tired of debugging people's networks with almost no information at all other than "this doesnt work". If I had a crystal ball, I would use it to win the Euromillions.

I am present on chiaki-ng discord's switch-support channel, where StreetPea has graciously allowed me to seed akira amongst existing chiaki-ng users. 

I will not respond to direct pings, please try to use the search button and/or [read the docs](https://chiaki-ng.github.io/akira) first and then post a message with details of what you've tried. 

I'd also love to hear if you're using this application and it works well for you.

If you find a bug or have a feature request, please help out and open a PR with the fix/implemented feature. 

## Features

### General

- **Basic remote play over an external network.** Same caveats as chiaki-ng, PSPlay, PSPortal, and the rest: you have to punch through to PSN for initiation. 
- **Multiple PSN profiles**
- **Select bitrate.**
- **Hidden menu** (think unlocking developer settings on Android) to raise the bitrate cap to 30k. You *request* a bitrate. The PS5 may or may not give it to you. It's not constant-bitrate encoding.
- Gyro support and reset including the ability to pick which controller drives gyro (default left)
- After many nights debugging with kkwong, input latency is comparable with running android on your switch.
- Switch away from mbedTLS to libnx crypto
- Hardware H.264 decode
- Stream debug menu with stats
- Stream disconnection ability
- **Fully supported in-app wireguard.** (No tailscale support will be forthcoming, stop asking)
- **Fully remappable input bindings**
- Ability to sleep the console on exit
- **FSR 1.0** with configurable filters
- Trophy page support
- Auto-registration over PSN, requires holepunching.
- Cross-subnet discovery (swept by unicast)
- AIA chain repair (when encountering a PSN node with only leaf TLS certs)

### Switch 1

- **Couch play** with multiple controllers: press L + R on a pad to pick who plays.
- Hardware HEVC decode

### Switch 2

- **Upscale up to 4K** with FSR (at your own performance penalty)
- Optional software HEVC decode
- Choice of Vulkan or drako3d renderer
- Colour adjustments in the stream menu

## How to get started
Please read the docs at [chiaki-ng.github.io/akira](https://chiaki-ng.github.io/akira)

---

This software was built with reference/code from:

- [Streetpea](https://github.com/streetpea/chiaki-ng) the original chiaki-ng code
- [Pylux](https://github.com/ForWard-Technologies-LLC/Pylux) for the PS Cloud Streaming implementation
- [moonlight-switch](https://github.com/XITRIX/Moonlight-Switch) XITRIX's deko3d renderer for moonlight for the deko3d bits
- [switchfin](https://github.com/dragonflylee/switchfin/blob/bbcf9037fc3b11a78f5e0b7489d9e776fff2d99c/scripts/switch/mpv/deko3d.patch#L371) The patches used by dragonflylee in switchfin
- [wiliwili](https://github.com/xfangfang/wiliwili) WiliWili for how to get started with this new borealis api.
- [duckstation](https://github.com/RSDuck/duckstation) Duckstation's uam fork for runtime shader compilation

## Credits

### General

- [PS5 icons by Zacksly, please support him here:](https://zacksly.itch.io/ps5-button-icons-and-controls)
- [Switch icons by zacksly, please support him here:](https://itch.io/queue/c/1334295/designs-by-zacksly?game_id=885118&password=)
- [Florian Grill (PXPlay dev](https://streamingdv.github.io/psplay/index.html) for the reverse engineering of the PS Remote Play API
- [Streetpea](https://github.com/streetpea/chiaki-ng) for chiaki-ng and your tireless effort in maintaining this library.
- [moonlight-switch](https://github.com/XITRIX/Moonlight-Switch) for the deko3d rendering code that I based it off with some changes 
- [thestr4ng3r](https://git.sr.ht/~thestr4ng3r/chiaki) for the original chiaki
- [devkitpro](https://github.com/devkitPro) for the associated homebrew packages
- [yellows8](https://github.com/devkitPro/curl/commits/libnx-backend/) for the work on the libnx backend which I used and updated for curl 8.18.0
- [xfangfang](https://github.com/xfangfang), [dragonflylee](https://github.com/dragonflylee), and [XITRIX](https://github.com/XITRIX) for all the work on borealis, moonlight, wiliwili, and switchfin which have made developing homebrew a much smoother experience due to all the examples avaliable.
- [kkwong](https://git.sr.ht/~kkwong/chiaki) for the initial hwacel and rumble patches
- H0neyBadger for the initial switch port, as well as all switch/chiaki contributors especially Egoistically and kkwong
- [QR Code generator](https://github.com/nayuki/QR-Code-generator) by Project Nayuki for the PS Store QR codes, vendored in.
- [micro-ecc](https://github.com/kmackay/micro-ecc) for the ECDH implementation that was vendored in.
- [vecteezy](https://www.vecteezy.com/vector-art/67445984-adorable-capybara-illustration-enjoying-a-drink) for the capybara logo.

### Switch 2

- [ouncebrew](https://github.com/ouncebrew) for providing a homebrew development environment.
- [drako3d](https://github.com/ouncebrew/drako3d) by PalindromicBreadLoaf and souldbminer, together with the underlying work on deko3d done by fincs.
- [uam2](https://github.com/ouncebrew/uam2) for providing shader compilation.
- [XITRIX](https://github.com/XITRIX) over from switch 1 moonlight who helped to test this on PS4.
- [aveao](https://github.com/aveao) who was helping with getting my env to a testable state.
- Red_Night for testing on fw 13.6.
