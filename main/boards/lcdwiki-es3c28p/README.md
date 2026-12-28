# LCD Wiki ES3C28P / ES3N28P

2.8-inch ESP32-S3 display module.

Documentation: [https://www.lcdwiki.com/2.8inch_ESP32-S3_Display](https://www.lcdwiki.com/2.8inch_ESP32-S3_Display)

One firmware covers both SKUs: ES3C28P has a capacitive touch panel, ES3N28P
does not. Touch is detected at startup and skipped when absent.

## Specifications

| Item | Value |
|------|-------|
| SoC | ESP32-S3, 16 MB flash, 8 MB OPI PSRAM |
| Display | 2.8" IPS, 240x320, ILI9341V over SPI (SPI2 on its IO MUX pins, 40 MHz; 80 MHz garbles it) |
| Touch | FT6336G capacitive, I2C 0x38 (ES3C28P only) |
| Audio | ES8311 codec, MEMS microphone, speaker amplifier |
| Other | RGB LED, MicroSD, battery charging with voltage ADC |

## Pins

| Function | GPIO |
|----------|------|
| LCD CS / DC / SCK / MOSI / MISO | 10 / 46 / 12 / 11 / 13 |
| LCD backlight | 45 (high = on) |
| LCD reset | shared with the ESP32-S3 EN reset |
| I2C SDA / SCL (codec, touch) | 16 / 15 |
| Touch reset / interrupt | 18 / 17 |
| I2S MCLK / BCLK / WS / DOUT / DIN | 4 / 5 / 7 / 8 / 6 |
| Amplifier enable | 1 (low = on) |
| RGB LED | 42 |
| Battery ADC | 9 |
| BOOT button | 0 |

## Home screen and apps

On boards with touch (ES3C28P) the device powers on to a welcome screen
(a robot face, "hello" and "please wait"). Once startup is done it opens a home
screen with ten apps, three large tiles a row (swipe up for the rest); when
activation or WiFi setup needs the user, the chatbot screen opens instead.
The board sleeps after a while with nothing going on (two minutes by default,
see Settings): no touch or BOOT, the chatbot idle (not listening, speaking or
playing a song or story), no SD card song playing, and the Clock app not open.
Asleep, the screen is black with the backlight off and the chatbot, wake word
and microphone stop. A touch anywhere or BOOT wakes it on the screen it slept
on; the waking touch presses nothing. The apps are
(`main/apps/launcher.*`):

The board starts offline (`CONFIG_NETWORK_ON_DEMAND`): WiFi, the update check
and the server connection start only when the chatbot is used — opening the
Chatbot app, a wake word, BOOT or the talk button. A wake word or button press
then starts the conversation once connected. It stays connected afterwards.
Until then the Clock has no time.

- **Chatbot**: the voice assistant with the robot eyes. A home button sits in
  the bottom-left corner. A conversation started from the home screen (wake
  word or BOOT) opens this app automatically.
- **Music**: plays MP3, M4A/AAC, FLAC and WAV files from the MicroSD card.
  It opens on a list of the folders that hold music (up to three levels deep;
  songs at the top of the card show as "SD card"). Tap a folder for its songs
  and a song to play it; previous and next stay in that folder. The back
  arrow returns to the folders without stopping the song. The bar below has
  shuffle, previous, play/pause, next and volume. Shuffle (lit while on, and
  remembered after a restart) plays the folder in a random order that holds
  every song once; a song tapped in the list starts a new order from it.
  BOOT is play/pause
  while this app is open. The chatbot is paused here (no wake word) so it
  never talks over the music; leaving the app stops playback and resumes it.
- **Stories**: fairy tales from the story library, picked by touch
  (`main/apps/stories_app.*`, rules in `story_logic.*` with a host test; the
  catalogue is in `main/music/music_library.cc`). The first page has the
  favorites, the best known stories, legends ("Sự tích..."), English stories
  and the rest by first letter. A tap on a story plays it: the first one
  connects WiFi, since stories stream from the library server. The player has
  a heart for the favorites (up to 50, NVS `stories`/`favorites`), previous,
  stop/play, next and volume, and a sleep timer: one story (the default), or
  story after story for 15, 30 or 60 minutes. Going back to the lists keeps
  the story playing, and its title in the top bar returns to the player;
  leaving the app stops it. The screen goes dark as for any story, and stays
  dark between two stories. The chatbot stays on: a wake word ends the story
  and opens it, and BOOT stops the story.
- **Games**: fifteen one-finger games in a menu that scrolls
  (`main/apps/games_app.*`). The chatbot is paused here too, and leaving the app
  ends the game.
  - *Tic-Tac-Toe*: your star against the robot, taking turns to go first. The
    robot sometimes misses a block, so children can win.
  - *Memory*: find the six pairs among twelve cards; the top bar counts moves.
  - *Snake*: tap above, below or beside the snake to turn that way. It speeds
    up as it grows. The top bar shows score/best, and the best score is kept.
  - *Copy Me*: watch the pads light up, then tap them in the same order. The
    sequence grows by one each round; the best score is kept.
  - *Bop the Bot*: tap the robots before they hide, in a 30-second round that
    gets faster. The bar under the title shows the time left; the best score
    is kept.
  - *Slide Puzzle*: slide the tiles next to the gap to put 1 to 8 back in order.
    The top bar counts moves.
  - *Four in a Row*: tap a column to drop your yellow disc, against the robot's
    blue ones, taking turns to go first. The robot sometimes misses a block.
  - *Quick Sums*: ten sums with three answers each, up to 10 and then up to 20.
    Only a right first try scores.
  - *Catch Stars*: slide a finger to move the basket. Dropping a star or catching
    a red mark costs one of three lives; the best score is kept.
  - *Robot Hop*: tap to jump over the blocks; it speeds up as you go. The best
    score is kept.
  - *Odd One Out*: tap the tile with a different color. The difference shrinks
    each round, one wrong tap ends the game, and the best score is kept.
  - *Lights Out*: a tap flips a light and the ones next to it; turn them all
    off. Each level starts further from all-off, the reached level is kept,
    and the refresh button tries the same puzzle again.
  - *Number Merge*: swipe the board, or use the arrow buttons, to slide the
    tiles; equal numbers that meet add up. Over when nothing can move; the best
    score is kept.
  - *How Many?*: count the pictures and tap the number, ten questions (up to 5
    pictures, then up to 10). Only a right first try scores.
  - *Balloon Pop*: tap the balloons before they float away. Three may escape;
    they rise faster as the score grows, and the best score is kept.
- **English**: English words for children, with Vietnamese meanings
  (`main/apps/english_app.*`, words in `english_words.cc`). Thirty-five
  topics in a menu that scrolls; topics that shared many words are merged:
  colors, numbers 1 to 20, things, animals (with the zoo and birds), fruits
  and vegetables, the body, food, vehicles, nature and weather, clothes,
  family, school, toys, jobs, feelings, the home (with the kitchen), sports,
  sea animals, insects, shapes, actions, musical instruments, places, the
  seasons (spring to winter, summer and winter things), space, greetings,
  everyday sentences ("Wash your hands.", "Raise your hand."), days and
  months, time words, the alphabet, tens up to one hundred, opposites,
  positions ("in front of"), questions ("How old are you?") and personality
  (pictures from the SD card, see below). A tile shows its topic's first
  picture. Each topic shows word
  cards (a color swatch, a digit or a picture, the English word and its
  meaning) and says the word; tap the picture to hear it again, and the arrows
  for the other cards. The mic button opens the chatbot, listening, to practise
  saying the word; the home button there ends the conversation, and the
  English tile brings the topic back. The games button lists the topic's
  games, ten questions each:
  - *Quiz*: pick the English word for the picture and meaning.
  - *Listen*: hear the word (the speaker button repeats it) and tap its
    picture out of three. The pictures on offer always look different, and
    topics without the clips or with fewer than three distinct pictures do
    not offer it.
  - *Spelling*: the word with one letter missing; pick the letter. Only
    single words of 3 to 11 letters are asked, and when a picture shows the
    first letter that letter is never the missing one.

  A wrong pick turns red and can be retried, but only a right first try
  scores; a right pick says the word. Words are not spoken during a
  conversation.
  The app keeps track of learning (`main/apps/english_progress.*` with a host
  test, NVS namespace `english`):
  - *Stars*: each topic's tile shows its best round in any game: one star from
    5 of 10, two from 8, three for all 10.
  - *Hard words*: a word missed at the first try comes up first in the next
    rounds of any topic and game that has it (up to six a round), until it is
    right at the first try twice. The latest 80 are kept.
  - *Days in a row*: a day counts when a round is finished; the menu's top bar
    shows the number, and from two days the result does too. The date comes
    from the server when the chatbot connects: a round finished before that
    counts for the day the clock is set, unless the device restarts first.
  Topics are kept by name, so renaming one resets its stars.
  The word clips and pictures live in `main/apps/english_assets/` and are
  packed into the assets partition: clips (about 2 KB each) from
  `scripts/gen_english_audio.py` (edge-tts, voice `en-US-JennyNeural`, 20%
  slower, made loud and clear for the small speaker), pictures
  (88x88 RGB565A8, 23 KB each) from `scripts/gen_english_images.py` (Noto Color
  Emoji, Apache License 2.0). After adding a word, give it an emoji in that
  script, run both scripts and flash the assets too. Without the pictures a
  card falls back to an icon or the word's first letter. The greeting,
  sentence, time and question topics use icons, the days, months, opposites
  and alphabet their first letter, and positions their icons: the 8 MB
  assets partition has only about 88 KB left.
  Pictures and clips the assets do not have are looked for on the SD card,
  in `english/` with the same names (`img_cup.bin`, `en_cup.ogg`), and read
  once into PSRAM (up to 2 MB). The kitchen things, the four seasons and the
  personality words have their pictures there:
  `python3 scripts/gen_english_images.py --sd OUT/english` writes them (30
  files, about 700 KB), then copy `english/` to the card's root. Without the
  card they show their icon or first letter as before. A phrase is spoken as written; its clip name drops the
  punctuation ("I'm fine." is `en_im_fine.ogg`), and in the quiz it is shown in
  the smaller theme font.
  The chatbot stays on here, so a wake word opens it. English words use the
  built-in Montserrat 28 font (`CONFIG_LV_FONT_MONTSERRAT_28`).
- **Calculator**: a keypad with + - x : (x and : are worked out before + and
  -, as at school), decimals, C to clear and a delete key. The line above the
  sum shows the answer so far; dividing by 0 shows a message. The rules are in
  `main/apps/calculator.*` with a host test. A wake word opens the chatbot.
- **Clock**: three pages, picked with the icons in the top bar.
  - *Timer*: the time and the date, from the clock the server
    sets when the chatbot connects ("Chưa có giờ" until then), and a countdown
    timer with 1, 3, 5 and 10 minute buttons, start/pause and reset. At the end
    00:00 blinks and a chime plays a few times. A wake word opens the chatbot;
    the timer keeps running meanwhile, but it stops when the app is left for
    another one.
  - *Alarm*: one daily alarm, hour and minute (steps of 5) with arrows, every
    day or Monday to Friday, and a switch. It rings over any app, also with
    the board asleep or a story's screen dark (it lights the screen): a chime
    every 2 seconds for 3 minutes, at volume 60 at least (put back after),
    with "Báo lại 5 phút" and "Tắt". It needs the clock from the server, and
    only rings when the chatbot is not talking.
  - *Night light*: the RGB LED as a soft light, in amber, pink, blue or green,
    for 30 minutes, an hour or all night (until the alarm rings or it is
    turned off). The chatbot's states still show on the LED while it talks.
    With the night light on, the screen goes dark by itself as on other
    pages; otherwise the Clock app keeps the screen on.
  The alarm, the night light's colour and length are saved in NVS `alarm`
  (`on`, `time` in minutes after midnight, `weekdays`, `nl_color`, `nl_len`);
  the night light itself starts off after a restart.
- **Draw**: finger painting on a white page with seven colors, an eraser,
  three brush sizes (the button with the dot) and a button that clears the
  page. The page stays until cleared or the device restarts; it is kept in
  PSRAM. A wake word opens the chatbot.
- **Piano**: eight colored keys from C to the next C (Đô Rê Mi Fa Sol La Si
  Đô). Tap a key, or slide along them; a new note cuts off the last. The notes
  are made on the device, not stored. Like Games, it pauses the chatbot.
- **Settings**: every setting in one place (`main/apps/settings_app.*`),
  in a list that scrolls. While the play time is limited, a sum for grown-ups
  (such as 7 x 15) must be answered on a keypad first; three wrong answers
  bring another sum.
  - *Volume*: a slider and -/+ buttons (steps of 10, saved in steps of 5),
    with a beep at the new level. It is the same volume the chatbot changes
    by voice, and the number follows when it does.
  - *Screen brightness*: 10-100%, following the finger and saved when it
    lifts (NVS `display`/`brightness`, which the chatbot's
    `self.screen.set_brightness` also uses; 100% until first set).
  - *Language*: Vietnamese (the default) or English, for what the
    screen shows, the chatbot's status line included. Two taps, then it
    restarts (NVS `display`/`english`). The chatbot itself does not change: its
    voice prompts and the language told to the server stay Vietnamese, as do
    the words' meanings in the English app and the stories. New texts in `main/apps` go through
    `Tr("Vietnamese", "English")` (`main/apps/language.h`).
  - *Sleep when unused*: off, 1, 2, 5 or 10 minutes (NVS `power`/`sleep_min`,
    2 by default).
  - *Deep sleep*: off, or after 5, 15, 30 or 60 minutes asleep (NVS
    `power`/`deep_min`, 15 by default). Not while charging, with the night
    light on, or with the alarm due within a few minutes. The chip powers
    down; a touch, BOOT or the alarm wakes it, which restarts the firmware
    (about 4 seconds to the home screen). For the alarm it wakes a minute
    (plus 0.5% of the time asleep) early and stays dark until it rings. The
    amplifier, backlight and touch reset are held through the sleep. The
    board keeps time in deep sleep on the internal 8 MHz/256 clock
    (`CONFIG_RTC_CLK_SRC_INT_8MD256`): measured 0.03% off over 5 minutes,
    against 1.2% on the default 136 kHz one. The current drawn has not been
    measured.
  - *Screen off during stories*: a switch (NVS `power`/`story_dark`, on by
    default).
  - *Play time for Games, Draw, Piano*: off, 15, 30, 45 or 60 minutes a day,
    with the minutes left today and a button for 15 more (NVS `playtime`:
    `limit`, `used` in seconds, `day`). Time counts only while one of those
    apps is open and the screen was touched in the last minute. A minute
    before the end a note says so; at the end the app closes, a note says
    "time is up for today", and the three tiles stay dim until the next day.
    The day changes only once the server has set the clock: without it,
    parents can give more time with the button.
  - *Sleep now* (only while charging) and *WiFi setup* (tap twice: the first
    tap asks again, so a child does not restart it into setup by accident).
  - The battery level and the firmware version.

The touch driver bridges gaps of up to 160 ms in a held touch, which some
panels drop several times a second, so one tap is one press.

The Clock, Draw and Piano logic (`main/apps/app_logic.*`), the alarm
(`main/apps/alarm_logic.*`) and the play time (`main/apps/play_time.*`) have
host tests.

The SD card must be FAT32. File names may use Vietnamese and other non-ASCII
characters (the board enables UTF-8 file names).

## Display

The screen shows animated robot eyes (`main/display/eye_display.h`, shared
with the bread-compact boards) that react to the emotion of each reply, with
the usual status bar and chat text underneath.

## Controls

- BOOT button: start or stop a conversation. Press during startup to enter
  WiFi configuration.
- Talk button (ES3C28P): the round mic button in the bottom-right corner
  does the same as BOOT. Blue is ready, green is listening, orange is the
  bot speaking (a tap interrupts), grey is busy. Taps elsewhere are ignored.
- While a song or story plays the button turns red with a stop icon; tap it
  (or press BOOT) to stop playback.
- While a story runs (the Stories app, or `self.story.play`), the screen goes
  dark after 15 seconds without a touch (Settings can turn this off). The story keeps playing; a touch or
  BOOT lights the screen again without doing anything else, and the screen
  comes back on by itself when the story ends.
- Hold anywhere on the chatbot screen for 3 seconds to enter WiFi
  configuration (or use Settings).

## Battery

The top-right corner shows the battery icon and percentage, refreshed every
10 seconds: red at 15% or below, a green bolt while charging. The TP4054
charge status is not wired to a GPIO, so `../lcdwiki-common/battery_gauge.*` works from the
voltage on GPIO9 (a 200k/200k divider), sampled every second: charging is a
USB connection to a computer, or the jump of 90 mV or more when a charger is
plugged in or pulled, or a steady rise over five minutes. Charging lifts the
reading above what the cell holds; the size of a plug or unplug jump is taken
as that offset (200 mV until one is seen, then kept in NVS as
battery/chg_jump) and taken off. Jumps under 100 mV, at power on, or once
topping off began are not used: the charger then gives little current and
the jump is small. On this board's cell the offset stays large
up to the charger's top voltage (243 mV unplugged at 4.16 V), so the top is
reached at about 70%. Once the reading is flat above 4.10 V for five minutes
the level climbs to 100% over 40 minutes. The last jump is also kept
(battery/last_jump, last_jump_at) and logged at start, since most jumps happen
on battery with no log to read. The shown level moves
1% at a time, up only while charging and down only otherwise. Each change is
logged with the voltage. Without a battery fitted the reading follows the
charger voltage.

## Build

```bash
python3 scripts/build.py lcdwiki-es3c28p
```

The pinout matches `freenove-esp32s3-display-2.8-lcd`, and this board reuses
its driver code. It has its own board type so OTA updates for one product are
never offered to the other.
