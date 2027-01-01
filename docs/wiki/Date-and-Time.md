# Date and Time

Settings → General → **Date & Time**, after the iPhone's page.

| Setting | Default | What it does |
| --- | --- | --- |
| 24-Hour Time | On | "21:41" everywhere, or "9:41 PM" ("9:41" in the status bar, as on an iPhone) |
| Date and time: Set automatically | On | SNTP sets the clock from `pool.ntp.org` while there's Wi-Fi |
| Now | | The date and time. With the switch above off, tap it to set them with wheels |
| Time zone: Set automatically | Off | Finds the time zone over Wi-Fi, below |
| Time zone | UTC | With the switch above off, tap it to choose: a common one, or any city, by region |

Anything that shows a time uses `solis_settings_format_time()`, so it follows 24-Hour Time.

The board's clock stops when the watch powers off: this board has no clock chip to keep the time (the 1.75, without the C, does). With Wi-Fi the time comes back a few seconds after starting; a time set by hand has to be set again.

On a board with a PCF85063A clock chip, `firmware/main/clock_chip.c` finds it at startup and uses it: the time is saved in it, as UTC, whenever SNTP or the user sets the clock, and read back at the next start. This hasn't been tried on a board that has one.

## Finding the time zone

The watch has no GPS, so it asks a server where its **internet address** is: one HTTPS request to `https://ipinfo.io/timezone`, which answers with a name such as `America/Panama`. It asks each time Wi-Fi connects, and once a day while it stays connected. A failure is tried again after a minute, then twice as long each time, up to an hour.

- **Privacy:** the request says nothing about the watch or its owner, but the service sees the address it comes from, as any server does. That's why it's off until turned on.
- **It can be wrong:** through a VPN, or with some mobile networks, the address is somewhere else. Turn it off and choose the time zone by hand.
- The answer comes from outside, so it's only used if it's the exact name of a zone the watch knows.

`firmware/main/zone.c` makes the request on a task of its own; `solis_settings.c` decides when, polls for the outcome and saves it. To use another service, change `URL` there: it must answer with only the zone's name, and the page's note in `page_date_time.c` names the service.

## The list of time zones

`ui/settings/solis_cities.c` is generated from the computer's copy of the IANA time zone database: every zone with its rule, daylight saving included, as a POSIX TZ string. Countries change their rules, so now and then, after updating the computer:

```bash
python3 tools/timezones/generate.py
```

The watch saves the city's name, so it follows the new rules after an update. Cities offered are those in the database's `zone.tab`; older names are kept too, because a lookup may still answer with one.

In the simulator, finding the time zone gives the Mac's own, after a second and without asking anyone.
