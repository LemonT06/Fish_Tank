# Fish_Tank

[繁體中文](README.md) | English

A pixel-art digital aquarium running on an ESP32-C3 and a small 240×240 ST7789 display. The fish swim, sleep, mate, lay eggs and grow old on their own, and the tank remembers its state after a power cut.

The repository currently contains `fish_v3`, the version whose visible area is calibrated for a 24.5mm lens.

> **Test status**: this version compiles and has been tested in a simulation on a computer, but this public version itself has not been flashed to a board yet (the author's v3 board runs the same aquarium code and differs only in the long-press screen and the birthday party). Average frame rates, measured in 57 situations on another ESP32-C3 board running the same aquarium code: about 38 frames per second with five ordinary fish, about 35 with the star dragon and a full tank of six, about 29–37 during breath attacks, about 28 in the black hole scene, about 27 in the galaxy battle, about 30 in the egg swap, about 40 while an egg hatches and about 26 during the New Year fireworks. For the version that added the dragon gate, the snowball and the golden look, five situations with six fish were measured again: about 31 while swimming, about 28 during the dragon gate, about 28 with three golden fish, about 31 while season fish do their moves and about 29 when those fish are golden. For the version that added the new sleeping and resting, tanks of six fish were measured: about 30 while swimming, about 31 while resting, about 31 with all asleep, about 31 while the dragon wakes up and about 27 with four glowing before they leave. The latest version, in which the dragon no longer stops to rest by day, has not been measured again. The other figures are from earlier versions. All of these are averages; the busiest moments briefly dip below 25. The nap timing, the partition check in the wireless update, and when limited fish appear for each holiday and season have only been compiled and simulated on a computer, not verified on the device.

<p align="center"><img src="images/scene_tank.gif" alt="The aquarium" width="438"></p>

> The pictures and animations on this page were generated on a computer by running the drawing code from `fish_v3.ino`. They are not photos of the device, and some scenes use hand-picked fish for demonstration. The fish, dragon, egg, crab and jellyfish pictures are made to loop, so their timing differs slightly from the device.

## Contents

[Fish](#fish) · [Limited fish](#limited-fish) · [Shark guest](#shark-guest) · [Eggs](#eggs) · [Interactions](#interactions) · [Crab](#crab) · [Jellyfish](#jellyfish) · [Effects](#effects) · [Holiday decorations](#holiday-decorations) · [Birthday surprise](#birthday-surprise) · [Connecting to WiFi](#connecting-to-wifi) · [Wireless update](#wireless-update) · [Controls](#controls) · [Hardware and wiring](#hardware-and-wiring) · [Building and flashing](#building-and-flashing)

## Fish

Ordinary fish, the dragon and season fish share at most 5 places, eggs included, and each is a different species. A holiday fish gets 1 extra place. Ordinary fish live about 5–7 days.

### Hungry, old or ready to leave

| Hungry: turns pale, then sinks | Ordinary fish growing old: yawning | Dragons and limited fish ready to leave: glowing |
|---|---|---|
| <img src="images/life_hungry.gif" alt="A hungry fish turns pale and finally sinks" width="260"> | <img src="images/life_old.gif" alt="An old fish yawns out a bubble" width="260"> | <img src="images/life_leaving.gif" alt="A glow around fish that are ready to leave" width="260"> |

- **Hungry**: after a few hours without food a fish slowly turns pale, and its colour returns once it has eaten. **After a day and a half (36 hours) without being fed it dies.** This goes for every fish, dragons and limited fish included. Time spent switched off does not count.
- **Death**: whether from hunger or old age, the fish slowly sinks to the bottom and the crab drags it away.
- **Ordinary fish growing old**: they swim more slowly, and now and then stop to yawn with their eyes closed and blow a big bubble.
- **Dragons and limited fish whose time has come**: they do not grow old. A warm yellow glow around the body slowly brightens and dims while they wait for you to send them off. A short press then starts the farewell, one fish at a time. **That press drops no food and does not count as feeding**, so press again to feed the others.

**Front and back depth**: every fish, dragons included, swims at a random depth in front of or behind the others, and slowly changes it, so the same fish is not always hidden. Two fish only swap places while they are not overlapping, so nothing suddenly jumps to the front. A fish about to do its special move first works its way to the front, and swims to an open spot if others are in the way.

**Turning**: each time, a fish randomly turns towards you (you see its face) or away from you (you see its back, and the tail swings across in front). Hats and markings turn with it. Dragons have their own way of turning.

<img src="images/turn_back.gif" alt="Top row: turning towards you. Bottom row: turning away" width="520">

Top row: turning towards you. Bottom row: turning away.

| Look | Name | Rarity | Effects |
|---|---|---|---|
| <img src="images/fish_clownfish.gif" alt="Clownfish" width="260"> | Clownfish | Common | — |
| <img src="images/fish_neon_tetra.gif" alt="Neon tetra" width="260"> | Neon tetra | Common | — |
| <img src="images/fish_butterflyfish.gif" alt="Butterflyfish" width="260"> | Butterflyfish | Common | — |
| <img src="images/fish_sakura_betta.gif" alt="Sakura half-moon betta" width="260"> | Sakura half-moon betta | ★ | A ring of pink stars and pink sparkles |
| <img src="images/fish_siamese_betta.gif" alt="Siamese betta" width="260"> | Siamese betta | ★★ | A pink and blue star ring with drifting pink and blue clouds |

### Dragon (★★★★★)

The rarest species. There is never more than one at a time, and it lives about 7–9 days. There are five kinds, each with its own breath, and a pearl follows every one of them. The gold, white, red and blue dragons have lightning around their bodies. The rarest is the **star dragon**, with twinkling stars on its body and three comets circling it: about 1 in 20 dragon eggs.

| Gold dragon | White dragon |
|---|---|
| <img src="images/dragon_gold.gif" alt="Gold dragon" width="340"> | <img src="images/dragon_white.gif" alt="White dragon" width="340"> |
| **Red dragon** | **Blue dragon** |
| <img src="images/dragon_red.gif" alt="Red dragon" width="340"> | <img src="images/dragon_blue.gif" alt="Blue dragon" width="340"> |
| **Star dragon (rarest)** |  |
| <img src="images/dragon_star.gif" alt="Star dragon" width="340"> |  |

### Limited fish

Limited fish appear only after the clock has been set by [connecting to WiFi](#connecting-to-wifi), and they do not wear the ordinary holiday outfits. The move in the middle of each picture is the fish's special move.

#### Holiday fish

They appear from 3 days before to 2 days after the holiday, one at a time, in 1 extra place. They are not bred: at any time during a holiday, if its egg has not been taken yet, the crab brings it out of the cave. This happens once per holiday, and the tank remembers it after a power cut. New Year and Christmas have two kinds each, and one is picked at random.

| Look | Egg | Name | When | Effect | Special move |
|---|---|---|---|---|---|
| <img src="images/limited_skeleton.gif" alt="Skeleton fish" width="260"> | <img src="images/egg_skeleton.gif" alt="Skeleton fish" width="84"> | Skeleton fish | Halloween (Oct 31) | Green glow and reaper mist all around it | Its bones drift apart and snap back together |
| <img src="images/limited_fortune.gif" alt="Fortune god fish" width="260"> | <img src="images/egg_fortune.gif" alt="Fortune god fish" width="84"> | Fortune god fish | New Year and Lunar New Year | Gold coins keep appearing around it | Spins and scatters coins |
| <img src="images/limited_nian.gif" alt="Nian beast fish" width="260"> | <img src="images/egg_nian.gif" alt="Nian beast fish" width="84"> | Nian beast fish | New Year and Lunar New Year | Scraps of red paper and red envelopes | Lets out a roar that sends red paper and envelopes flying |
| <img src="images/limited_skylamp.gif" alt="Sky lantern fish" width="260"> | <img src="images/egg_skylamp.gif" alt="Sky lantern fish" width="84"> | Sky lantern fish | Lantern Festival | Flickering flame, with small lanterns drifting far away | Makes a wish: a glowing 福 (blessing) rises, small lanterns follow and burst into starlight |
| <img src="images/limited_eggfish.gif" alt="Easter egg fish" width="260"> | <img src="images/egg_eggfish.gif" alt="Easter egg fish" width="84"> | Easter egg fish | Easter | Coloured confetti and tiny eggs | Opens its own egg body: a chick peeks out, sweets and tiny eggs pop up, then it closes again |
| <img src="images/limited_dragonboat.gif" alt="Dragon boat fish" width="260"> | <img src="images/egg_dragonboat.gif" alt="Dragon boat fish" width="84"> | Dragon boat fish | Dragon Boat Festival | Splashes from its paddles | Dragon boat race: rows faster and faster to the drum, then dashes for the flag |
| <img src="images/limited_rabbit.gif" alt="Jade rabbit fish" width="260"> | <img src="images/egg_rabbit.gif" alt="Jade rabbit fish" width="84"> | Jade rabbit fish | Mid-Autumn Festival | A full moon and stars behind it | A mooncake drops from the moon and it eats it bite by bite, then hops for joy |
| <img src="images/limited_santa.gif" alt="Santa fish" width="260"> | <img src="images/egg_santa.gif" alt="Santa fish" width="84"> | Santa fish | Christmas (Dec 25) | Falling presents, snowflakes and gold stars | Leaps up and throws presents |
| <img src="images/limited_ice.gif" alt="Ice fish" width="260"> | <img src="images/egg_ice.gif" alt="Ice fish" width="84"> | Ice fish | Christmas (Dec 25) | Ice-blue star rings, snowflakes and cold mist | Now and then freezes the fish in front of it for a moment |

| The ice fish freezes the fish in front, then it thaws | The crab brings out a holiday egg |
|---|---|
| <img src="images/ice_freeze.gif" alt="The ice fish freezes the fish in front" width="260"> | <img src="images/crab_holiday_egg.gif" alt="The crab brings out a holiday egg" width="260"> |

#### Season fish

They share the 5 places with the ordinary fish and are bred like them, but only in their own season and one at a time.

| Look | Egg | Name | When | Effect | Special move |
|---|---|---|---|---|---|
| <img src="images/limited_koi.gif" alt="Sakura koi" width="260"> | <img src="images/egg_koi.gif" alt="Sakura koi" width="84"> | Sakura koi | Spring (Mar–May) | Falling petals | Shakes a fortune box; a stick pops out, lands in front of it and opens to 大吉 (great luck) |
| <img src="images/limited_firefly.gif" alt="Firefly fish" width="260"> | <img src="images/egg_firefly.gif" alt="Firefly fish" width="84"> | Firefly fish | Summer (Jun–Aug) | A blinking tail and a swarm of fireflies | Glows brightly and the fireflies gather round |
| <img src="images/limited_maple.gif" alt="Maple fish" width="260"> | <img src="images/egg_maple.gif" alt="Maple fish" width="84"> | Maple fish | Autumn (Sep–Nov) | A maple-leaf tail with leaves falling behind it | Spins and whirls up the leaves |
| <img src="images/limited_snow.gif" alt="Snowflake fish" width="260"> | <img src="images/egg_snow.gif" alt="Snowflake fish" width="84"> | Snowflake fish | Winter (Dec–Feb) | Snowflakes drifting around it | Whips up a blizzard, rolls a snowball and heads it down to the floor, where it bursts into a giant snowflake |

| The snowball buries the crab, which shakes itself free |
|---|
| <img src="images/snow_crab.gif" alt="The snowball buries the crab, which shakes itself free" width="260"> |

#### Limited fish farewells

Limited fish do not sink like ordinary ones when they grow old. Each kind has its own way of leaving. When its time comes it stays in the tank, glowing, and waits: **the farewell only starts with a short press**, one fish at a time, from wherever it is swimming.

| <img src="images/bye_skeleton.gif" alt="Skeleton fish" width="219"><br>**Skeleton fish**<br>The reaper cuts a rift with his glowing green scythe and it swims in | <img src="images/bye_fortune.gif" alt="Fortune fish" width="219"><br>**Fortune fish**<br>A lucky cloud appears and carries it up | <img src="images/bye_nian.gif" alt="Nian fish" width="219"><br>**Nian fish**<br>The crab throws firecrackers and scares it away |
|:---:|:---:|:---:|
| <img src="images/bye_skylamp.gif" alt="Sky lantern fish" width="219"><br>**Sky lantern fish**<br>Its flame grows and it rises with the little lanterns | <img src="images/bye_eggfish.gif" alt="Easter egg fish" width="219"><br>**Easter egg fish**<br>Turns into an Easter egg that cracks open into butterflies | <img src="images/bye_dragonboat.gif" alt="Dragon boat fish" width="219"><br>**Dragon boat fish**<br>Hears the drum and races small dragon boats over the finish line |
| <img src="images/bye_rabbit.gif" alt="Jade rabbit fish" width="219"><br>**Jade rabbit fish**<br>Chang'e takes it in her arms and flies into the moon, leaving their shadow on it | <img src="images/bye_santa.gif" alt="Santa fish" width="219"><br>**Santa fish**<br>A reindeer sleigh picks it up and drops gifts on the way | <img src="images/bye_ice.gif" alt="Ice fish" width="219"><br>**Ice fish**<br>Becomes an ice crystal flower that shatters into snowflakes under an aurora |
| <img src="images/bye_koi.gif" alt="Sakura koi" width="219"><br>**Sakura koi**<br>Leaps through a torii gate and turns into petals | <img src="images/bye_firefly.gif" alt="Firefly fish" width="219"><br>**Firefly fish**<br>Becomes a swarm of fireflies that turn into stars | <img src="images/bye_maple.gif" alt="Maple fish" width="219"><br>**Maple fish**<br>Turns into a big maple leaf and drifts off on the wind |
| <img src="images/bye_snow.gif" alt="Snowflake fish" width="219"><br>**Snowflake fish**<br>Its body turns to snow and the hat, nose and scarf inside drop onto a snowman built from the ground up, which then melts away |  |  |

### Shark guest

<p align="center"><img src="images/shark.gif" alt="A shark chasing the fish" width="330"></p>

It swims in from outside the screen now and then and chases the fish. It never eats them, and leaves after a while.

## Eggs

An egg has the same colour as the fish inside, so you can tell what will hatch. The one exception is the star dragon's egg, which starts out disguised as an ordinary one. As hatching gets closer, the egg gives hints step by step; see [Hatching](#hatching). Limited fish eggs also have their own effects around them, such as green fog for the skeleton fish, gold coins for the fortune fish and falling snow for the snowflake fish.

| Egg | Hatches into | Appearance |
|---|---|---|
| <img src="images/egg_clownfish.gif" alt="Clownfish" width="66"> | Clownfish | Orange |
| <img src="images/egg_neon_tetra.gif" alt="Neon tetra" width="66"> | Neon tetra | Blue |
| <img src="images/egg_butterflyfish.gif" alt="Butterflyfish" width="66"> | Butterflyfish | Yellow |
| <img src="images/egg_sakura_betta.gif" alt="Sakura half-moon betta" width="66"> | Sakura half-moon betta | Pink, with a halo and a small star |
| <img src="images/egg_siamese_betta.gif" alt="Siamese betta" width="66"> | Siamese betta | Pink with blue, or blue with pink (this fish has two colourings), with a halo and a small star |
| <img src="images/egg_dragon_gold.gif" alt="Gold dragon" width="66"> | Gold dragon | Gold, circled by two small pearls with light trails, with occasional electric arcs |
| <img src="images/egg_dragon_white.gif" alt="White dragon" width="66"> | White dragon | White, circled by two small pearls with light trails, with occasional electric arcs |
| <img src="images/egg_dragon_red.gif" alt="Red dragon" width="66"> | Red dragon | Red, circled by two small pearls with light trails, with occasional electric arcs |
| <img src="images/egg_dragon_blue.gif" alt="Blue dragon" width="66"> | Blue dragon | Blue, circled by two small pearls with light trails, with occasional electric arcs |
| <img src="images/egg_dragon_star.gif" alt="Star dragon" width="116"> | Star dragon | Looks like a clownfish, neon tetra or butterflyfish egg at first. Half an hour later it is swapped for this one: purple, with a turning galaxy behind it and the same two pearls around it |

### The star dragon's egg swap

<p align="center"><img src="images/star_egg_swap.gif" alt="The dragon's hand reaches out of a rift and swaps the ordinary egg for the star dragon's" width="438"></p>

When it is laid, a star dragon's egg is disguised as the egg of one of the three ordinary species. Half an hour later a thin slit appears beside it, and a small claw grows out of the slit and cuts it open from top to bottom. The dragon's hand then reaches out sideways, takes the ordinary egg and puts down the star dragon's egg with its galaxy. Whether an egg is a star dragon is decided at mating; the swap does not change the odds.

### Hatching

| Clownfish | Ice fish | Gold dragon |
|---|---|---|
| <img src="images/hatch_clownfish.gif" alt="Clownfish" width="260"> | <img src="images/hatch_ice_fish.gif" alt="Ice fish" width="260"> | <img src="images/hatch_dragon_gold.gif" alt="Gold dragon" width="260"> |

Once the egg has sunk to the bottom, its look tells you how long is left:

| 30 minutes left | 20 minutes left | 10 minutes left | 5 minutes left | 1 minute left |
|---|---|---|---|---|
| <img src="images/egg_hint_1.gif" alt="A pair of eyes appears" width="96"> | <img src="images/egg_hint_2.gif" alt="Shakes now and then" width="96"> | <img src="images/egg_hint_3.gif" alt="Shakes, stops, shakes again" width="96"> | <img src="images/egg_hint_4.gif" alt="A small crack at the top" width="96"> | <img src="images/egg_hint_5.gif" alt="The crack reaches halfway down" width="96"> |
| A pair of eyes appears | Shakes now and then | Shakes, stops, shakes again | A small crack at the top | The crack reaches halfway down |

In the last 2 seconds the crack runs all the way down and the shell rolls apart into a left and a right half. The young fish unfolds from very small, shows a heart and swims off. The first two eggs hatch quickly, so their hints are shortened in proportion. The animations above are sped up. The real hatching times are:

| Egg | Hatching time |
|---|---|
| The first two | About 15 seconds |
| First egg after mating | 1 hour |
| Second egg from the same mating | 1 hour 5 minutes |
| Star dragon | Half an hour in disguise, then the time above, counted from the swap |

- **The first two eggs**: the crab carries one clownfish egg and one neon tetra egg out of its cave. After a reset, it waits for a short press before fetching them. When every fish has gone, it fetches two new ones.
- **Growing up**: young fish grow little by little, and their fins fill in gradually from the body outwards, so they never jump in size.
- **Later eggs**: laid by an adult male and female after mating, 1–2 at a time.
- **Rarity**: each egg first has a 3.5% chance of being a dragon (if there is none in the tank), and about 1 in 20 of those is a star dragon. Otherwise it has a 28% chance of being a starred species, or 55% if either parent is one. Species already in the tank are re-rolled, so the actual odds depend on which fish you have.

<p align="center"><img src="images/scene_start.gif" alt="The crab brings out two eggs, which then hatch" width="330"></p>

## Interactions

| Feeding | Waking sleeping fish | Dancing and laying eggs |
|---|---|---|
| <img src="images/scene_feed.gif" alt="Feeding" width="260"> | <img src="images/scene_sleep.gif" alt="Waking sleeping fish" width="260"> | <img src="images/scene_mating.gif" alt="Dancing and laying eggs" width="260"> |

- **Feeding**: a tap drops 3 coloured pellets that splash into the water and sway as they sink. Fish that are not full swim over to eat, and the pellet breaks into crumbs and a heart appears when they do. Food makes young fish grow faster and lets adults mate again sooner.
- **Waking**: feeding wakes sleeping fish. They show an angry mark and take a while to go back to sleep.
- **Dancing**: a pair of adults meet, swim side by side while swapping places, then go down to the bottom to lay eggs. Dragons do not breed.
- **Sleeping**: fish nap about every 50–75 minutes during the day, for 30–60 seconds. Once the clock is set, they also sleep at night, from 10 pm to 6 am, dropping off one after another within about two minutes and waking one by one in the morning. A fish slows down before falling asleep and swims on if the spot is too crowded; its fins keep swaying slowly while it sleeps. The dragon curls up head first, its body following the same path; when it wakes, the head swims forward and draws the body out of the coil.
- **Resting**: fish that are awake sometimes stop for a few seconds, fins moving gently, then slowly swim on. The dragon is the exception: it swims all day and only curls up to sleep at night.

  <img src="images/dragon_sleep.gif" alt="The dragon curling up to sleep and swimming out when it wakes" width="600">

### What the dragon does

| Giving the crab a ride | Chasing the pearl | Leaping out of the water |
|---|---|---|
| <img src="images/scene_ride.gif" alt="Giving the crab a ride" width="260"> | <img src="images/scene_pearl.gif" alt="Chasing the pearl" width="260"> | <img src="images/scene_leap.gif" alt="Leaping out of the water" width="260"> |

| Farewell ascent | The star dragon's rift |
|---|---|
| <img src="images/scene_farewell.gif" alt="Farewell ascent" width="260"> | <img src="images/rift_fish_skin.gif" alt="The star dragon's rift" width="260"> |

| Leaping the dragon gate | Golden fish doing their moves |
|---|---|
| <img src="images/scene_gate.gif" alt="Leaping the dragon gate" width="260"> | <img src="images/gold_acts.gif" alt="Golden fish doing their moves" width="260"> |

- **Leaping the dragon gate**: the dragon drops its pearl to the bottom, where it raises a gate and settles on the roof. The dragon breathes golden light on one fish, which leaps over the gate, turns gold and grows little dragon horns. The pearl then returns to the dragon and the gate sinks away. All five kinds of dragon do this, at least 45–75 minutes apart and never while the shark is visiting.
- **Golden look**: it lasts about 20 seconds. If the fish does its special move in that time, the effects are golden too, such as a golden snowball or a golden fortune box. The horns vanish together with the gold.

**Breath**: each kind of dragon has its own element. When it stops, whatever it has already breathed out flies on and fades. A fish caught in the breath reacts in its own way, but is never hurt and recovers after a few seconds:

| | | |
|---|---|---|
| <img src="images/breath_gold.gif" alt="Gold dragon" width="219"><br>**Gold dragon**<br>A golden beam with rings travelling along it; the fish turns to gold for a moment | <img src="images/breath_white.gif" alt="White dragon" width="219"><br>**White dragon**<br>Frost and snowflakes; the fish is frozen in a block of ice until it thaws | <img src="images/breath_red.gif" alt="Red dragon" width="219"><br>**Red dragon**<br>Fire; the fish holds still while it is covered in soot, then shakes the soot off as dust |
| <img src="images/breath_blue.gif" alt="Blue dragon" width="219"><br>**Blue dragon**<br>Blue-white lightning; the fish goes stiff, then keeps getting small after-shocks as it swims on | <img src="images/breath_star.gif" alt="Star dragon" width="219"><br>**Star dragon**<br>Stars spiralling out; the fish spins, shrinks and vanishes, then spins back into view somewhere else |  |

- From time to time it performs by itself: a somersault, coiling up, chasing its pearl, leaping out of the water, breathing, raising the dragon gate, or taking the frightened crab for a ride and putting it down again. It performs soon after eating.
- **Farewell ascent**: a dragon at the end of its life does not leave straight away. It glows and waits for a short press, then coils up, whips up a tornado and rides it upwards. The surface is pulled into a whirlpool and the other fish are swept around for a few turns, then swim on once it stops.
- **The star dragon's farewell**: instead of a tornado, it swipes its claw downwards, tearing a rift in space from top to bottom, and swims in. Curious fish nearby follow it, two at most, the second right behind the first. They get kicked back out by the dragon's claw, tumble away and see stars before the rift closes. Stars then fly out from that spot, form a dragon constellation in the water and slowly drift apart.
- **Starry look**: fish that have been inside the rift come out in the colours of a starry sky. The look lasts 1 hour and then slowly fades back to their own colours. The countdown continues after a power cut.

| The starry look fading back to normal |
|---|
| <img src="images/star_fish_fade.gif" alt="The starry look fading back to normal" width="260"> |

**Moves only the star dragon has**

| Meteors into a black hole | Through a rift and out the other side | Fighting aliens in a galaxy |
|---|---|---|
| <img src="images/star_hole.gif" alt="Meteors into a black hole" width="260"> | <img src="images/star_blink.gif" alt="Through a rift and out the other side" width="260"> | <img src="images/star_galaxy_fight.gif" alt="Fighting aliens in a galaxy" width="260"> |

| Hologram glow | Constellation | Twin dragons |
|---|---|---|
| <img src="images/star_holo.gif" alt="Hologram glow" width="260"> | <img src="images/star_constellation.gif" alt="Constellation" width="260"> | <img src="images/star_split.gif" alt="Twin dragons" width="260"> |

- **Hologram glow**: every few seconds a stretch of neon cyan or magenta light flows from head to tail. The scales it passes fade into a glowing wireframe and back again.
- **Star trail**: as it swims, its tail scatters a trail of twinkling stars, large and small, that slowly drift apart.
- **Meteors into a black hole**: meteors fall behind the circling dragon, which sweeps them round and round, closer and closer to the middle, until they gather into a ball of light that collapses into a black hole. The dragon grabs it with its front claws, squeezes it smaller and smaller and eats it, and light runs down its body. This is its rarest move.
- **Black hole look**: after eating the black hole, its whole body glows orange-red and small planets circle it for 1 hour. The countdown continues after a power cut.
- **Galaxy battle**: it coils up and spins out a large galaxy, and alien saucers fly out of it. The dragon turns its head to aim, opens its mouth and drives them off with stars and its breath, while the other fish hide near the bottom.

| The black hole look |
|---|
| <img src="images/star_void.gif" alt="The black hole look" width="260"> |

- **Constellation**: it lights up stars as it swims, joining them into a dragon constellation.
- **Twin dragons**: swimming upwards, it splits into two, one pink and one cyan. Each takes one side of the tank and they cross once in the middle. Then both come back to the centre line, swim up side by side, slowly overlap and become one.

## Crab

The caretaker of the tank lives in the rock cave on the right. It decides what to do by itself, so there is nothing to press.

| Strolling | Waving its claws | Hiding behind a plant |
|---|---|---|
| <img src="images/crab_walk.gif" alt="Strolling" width="260"> | <img src="images/crab_wave.gif" alt="Waving its claws" width="260"> | <img src="images/crab_hide.gif" alt="Hiding behind a plant" width="260"> |

| Bringing two eggs out of the cave | Trimming plants | Startled awake, then hauling a fish away |
|---|---|---|
| <img src="images/crab_eggs.gif" alt="Bringing two eggs out of the cave" width="260"> | <img src="images/crab_trim.gif" alt="Trimming plants" width="260"> | <img src="images/crab_haul.gif" alt="Startled awake, then hauling a fish away" width="260"> |

| Going home to sleep | Riding the dragon |
|---|---|
| <img src="images/crab_sleep.gif" alt="Going home to sleep" width="260"> | <img src="images/scene_ride.gif" alt="Riding the dragon" width="260"> |

- **Strolling, waving, hiding**: its everyday behaviour, chosen at random. When it hides, it grabs a plant and bends it over.
- **Carrying eggs**: after a reset and a short press, or when every fish has gone, it reaches into the cave for two eggs, carries them out on its claws, puts them down one by one and waves happily.
- **Trimming**: when a plant grows too long, it walks over and snips it. The clippings float down.
- **Hauling**: when a fish has sunk to the bottom, it drags the fish off the screen. If it is in the cave at the time, the thud makes it jump first.
- **Going home to sleep**: it rests in the cave now and then, and every 4–5 hours it sleeps there for 20 minutes with Zzz floating out.
- **Buried by a snowball**: the snowflake fish's snowball sometimes lands on it. It is covered by a pile of snow with only its eyes showing, then wriggles from side to side and shakes the snow off.
- **Riding the dragon**: sometimes the dragon scoops it up from below for a lap. It flails its claws and sweats, and stays dizzy for a moment after being put down.
- **Next in line**: a crab lives about 8–11 days and grows slowly. When it is gone, a young crab walks in from outside to take over.

## Jellyfish

<p align="center"><img src="images/jellyfish.gif" alt="Jellyfish" width="186"></p>

It shoots upwards when its bell closes, sinks slowly when it opens, and keeps drifting back and forth across the tank. The bell is translucent, and points of light run down its tentacles.

Now and then it also performs: it dashes in a stream of bubbles, folds up and sinks slowly, or sends out rings of light.

| Dashing with bubbles | Rings of light | Folding up and sinking |
|---|---|---|
| <img src="images/jelly_dash.gif" alt="Dashing with bubbles" width="219"> | <img src="images/jelly_glow.gif" alt="Rings of light" width="219"> | <img src="images/jelly_sink.gif" alt="Folding up and sinking" width="219"> |

## Effects

| Sea-water transition | New Year countdown and fireworks |
|---|---|
| <img src="images/scene_wipe.gif" alt="Sea-water transition" width="260"> | <img src="images/scene_fireworks.gif" alt="New Year countdown and fireworks" width="260"> |

- **Rare fish**: star rings, sparkles, clouds, snowflakes and electric arcs (see [Fish](#fish)), plus their own halo when they pass away
- **Water surface**: moving waves, with ripples when food lands or a large bubble reaches the top
- **Changing screens**: a wave of bubbly sea water sweeps upwards
- **Small touches**: hearts, Zzz, angry marks, leaf clippings and bubbles

## Holiday decorations

From 3 days before to 2 days after each holiday, the fish dress up.

| Holiday | Outfit | Scene |
|---|---|---|
| Christmas (Dec 25) | Santa hat | <img src="images/holiday_xmas.gif" alt="Christmas (Dec 25)" width="240"> |
| New Year (Jan 1) | Golden jewelled crown | <img src="images/holiday_newyear.gif" alt="New Year (Jan 1)" width="240"> |
| Lunar New Year (first day) | Red and gold God of Wealth hat | <img src="images/holiday_cny.gif" alt="Lunar New Year (first day)" width="240"> |
| Lantern Festival | A bowl of sweet rice balls on its head | <img src="images/holiday_lantern.gif" alt="Lantern Festival" width="207"> |
| Easter | Painted eggshell hat | <img src="images/holiday_easter.gif" alt="Easter" width="207"> |
| Spring (Apr 4) | Cherry blossom with small leaves | <img src="images/holiday_spring.gif" alt="Spring (Apr 4)" width="240"> |
| Dragon Boat Festival | Rice dumpling hat | <img src="images/holiday_dragonboat.gif" alt="Dragon Boat Festival" width="207"> |
| Summer (Jul 7) | Gold-framed sunglasses | <img src="images/holiday_summer.gif" alt="Summer (Jul 7)" width="240"> |
| Mid-Autumn Festival | A red and gold lantern held in the fin | <img src="images/holiday_moon.gif" alt="Mid-Autumn Festival" width="240"> |
| Halloween (Oct 31) | Witch hat | <img src="images/holiday_halloween.gif" alt="Halloween (Oct 31)" width="240"> |

**New Year's Eve**: the last 10 seconds of December 31 are counted down, followed by fireworks and the new year in large digits while the fish gather to celebrate.

Holidays need the clock to be set by [connecting to WiFi](#connecting-to-wifi). The dates of Lunar New Year, the Lantern Festival, the Dragon Boat Festival and the Mid-Autumn Festival are stored in the code and cover 2027–2035.

## Connecting to WiFi

WiFi is used only to **set the clock** and is switched off afterwards. The aquarium works without it, but you will not get:

- Holiday outfits and decorations
- The New Year countdown and fireworks
- Night-time sleep

| Connecting at startup | First-time setup |
|---|---|
| <img src="images/screen_wifi.gif" alt="Connecting at startup" width="300"> | <img src="images/screen_wifi_setup.png" alt="WiFi setup screen" width="300"> |

**First-time setup**
1. If the board cannot reach a saved network at startup, it shows the "WiFi setup" screen.
2. Connect your phone to the `CyberTank_Setup` WiFi network.
3. On the page that pops up, press "Connect WiFi", choose your network and enter its password. If no page appears, open `http://192.168.4.1`.

- The network name and password are stored only on the board, which reconnects by itself at the next startup.
- Tap to skip if you do not want to connect. If a network was saved earlier, the board keeps retrying in the background.
- While this screen is open, the board also keeps looking for the saved network and connects when it finds it.

## Wireless update

You can update the program from a phone or computer browser, without USB and without your home WiFi. The saved tank is kept.

<p align="center"><img src="images/screen_update.gif" alt="Update screen" width="300"></p>

1. In the Arduino IDE, choose "Sketch > Export Compiled Binary" to get `fish_v3.ino.bin`.
2. Restart the board and tap when "Tap to update" appears at the bottom of the screen.
3. Connect a phone or computer to the `Fish_Update` WiFi network and open `http://192.168.4.1` in a browser.
4. Press "Update", then select the `.bin` file and upload it. The little fish shows the progress. **Do not cut the power.**
5. The board restarts by itself when it is done.

- The board must already be running this program. The first time, [flash it over USB](#building-and-flashing).
- Files that are not valid are rejected. If the upload is interrupted, the board still starts with the old program and you can try again.
- The check only confirms that the file is an ESP32-C3 program. It cannot tell which board it is meant for, so make sure you pick the right file.
- To leave the update screen, tap once and the board starts normally.

`CyberTank_Setup` and `Fish_Update` are WiFi hotspots without a password. Each is only on while its own screen is open.

## Birthday surprise

At midnight at the start of a birthday, a big present grows from the middle of the screen, the background turns black and the present keeps wobbling. Tap to open it and the tank is set for a party, with a cake, balloons, confetti and HAPPY BIRTHDAY.

<img src="images/birthday.gif" alt="Birthday surprise" width="219">

- The party stays all day, and the fish wear birthday hats (limited fish do not). A short press still feeds them.
- After midnight the candles go out, the balloons and hats float away, the cake is put away, and the sea-water transition brings back the usual scene.
- If the board restarts on that day, the present appears once more.
- The clock has to be set by [connecting to WiFi](#connecting-to-wifi). The dates are in `BDAYS` in the code, and there can be several.

## Hardware and wiring

- ESP32-C3 development board (4MB flash)
- ST7789 SPI display, 240×240
- Touch module (outputs high when touched)
- 24.5mm lens

| Function | GPIO |
|---|---|
| Display SCL | 4 |
| Display SDA | 6 |
| Display DC | 3 |
| Display CS | 7 |
| Display RST | 5 |
| Display backlight | 10 |
| Touch GND | 0 |
| Touch VCC | 1 |
| Touch SIG | 2 |
| Button (on-board BOOT) | 9 |

GPIO 0 and 1 supply the touch module's GND and VCC. The display's own power wiring is not defined in the code, so follow the specifications of your display module.

## Development environment

| Item | Version |
|---|---|
| Arduino ESP32 core (Espressif) | 3.3.12 |
| LovyanGFX | 1.3.2 |
| WiFiManager (tzapu) | 2.0.17 |

These are the versions used to compile this code. Other versions have not been tested.

Settings in the Arduino IDE "Tools" menu:

| Setting | Value |
|---|---|
| Board | ESP32C3 Dev Module |
| **Partition Scheme** | **Custom** |
| CPU Frequency | 160MHz |
| Flash Mode | DIO |
| Flash Frequency | 80MHz |
| Flash Size | 4MB |
| USB CDC On Boot | Enabled |

The partition scheme must be Custom, with `partitions.csv` in the same folder as `fish_v3.ino`. It splits the 4MB into two 1,984KB app partitions: the program does not fit in the default one, and wireless updates need two. The IDE may show a 16MB program limit when uploading. That is wrong; the real limit is 2,031,616 bytes. Flash Mode must be DIO.

If the board was last flashed with an older version using Minimal SPIFFS, flash it over USB the first time so that it gets the new partitions.

## Building and flashing

**Over USB**
1. Install the ESP32 core and the two libraries listed above.
2. Open `fish_v3/fish_v3.ino` in the Arduino IDE.
3. Apply the settings in the table, select the port and upload.

Once the program is on the board, you can also use the [wireless update](#wireless-update).

## Controls

The touch module and the BOOT button do the same thing.

| Action | Result |
|---|---|
| Short press | Feed the fish (the first press after a reset sends the crab for the eggs instead); this wakes any that are asleep. While a dragon or limited fish is glowing, the press only sends it off and drops no food |
| Hold for 6 seconds | Reset the tank; the crab waits for a short press, then fetches two eggs to start again |

## Adjustable settings

All of these are near the top of `fish_v3.ino`:

| Name | Purpose |
|---|---|
| `DEMO_FAST_MODE` | Set to `true` to greatly speed up growth and hatching for testing |
| `VIEW_X0`, `VIEW_X1`, `VIEW_Y0`, `VIEW_Y1` | The area visible through the lens |
| `SCREEN_ROTATION` | Display orientation |
| `LCD_SPI_HZ` | Display transfer speed; if you see noise, change it back to `32000000UL` |
| `FORCE_HOLIDAY_TEST`, `FORCE_NYE_TEST` | Force a holiday look or the New Year screen for testing |

## File structure

```
Fish_Tank/
├── README.md          # Traditional Chinese
├── README.en.md       # English
├── LICENSE            # full text of the CC BY-NC 4.0 license
├── images/            # pictures and animations for the READMEs
└── fish_v3/
    ├── fish_v3.ino    # all of the code and pixel art
    └── partitions.csv # how the 4MB is divided (used by the Custom partition scheme)
```

## Copyright and license

© 2026 LemonT06

The idea of an electronic aquarium is not originally mine, but everything inside the tank (the fish, animations and interactions) is my own work.

The code, pixel art and animations in this project are licensed under [CC BY-NC 4.0](https://creativecommons.org/licenses/by-nc/4.0/); see [LICENSE](LICENSE) for the full text. You may share and adapt them as long as you credit LemonT06, link to the license, say whether you made changes, and do not use them commercially.

The libraries used (LovyanGFX, WiFiManager and others) are under their own licenses.
