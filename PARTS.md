# The parts box

For whoever is helping with a new JT-4000 Micro firmware. The owner describes a feeling or a picture, not code. **Start here:** find the
parts that are nearest, tell him what we already have, and build only what's missing. The code is `source/FIRMSHOP/engine.c`.

## Three ways to answer an idea
1. **It's already in the box.** Name the five parts, and he dials them in on the Brick (HATCHERY, then Y).
2. **One piece is missing.** Add a body, behavior, hands or face at the END of its list. See NOTES.md, "FIRMSHOP". Numbers never change meaning.
3. **It needs its own rules.** A firmware of its own in `source/NAME/main.c`. Copy bodies out of engine.c: each is one function plus its state.
   TIDEPOOL is the example of a world with its own logic.

He likes: UNDERGLOW (warm mask, something cold underneath, it slips when left alone), drones, chance, living things, tiny worlds.
He doesn't want: reverbs, delays, effects. The sound engine is what matters.

## Bodies (what makes the sound). Any one can also be UNDER another
"Character" (chr) runs from the left of the arrow to the right.

| Part | Method | Feels like | Character |
|---|---|---|---|
| GLOW | additive, slow beating, sparse noise | warmth, held light | dark -> bright and sandy |
| SWARM | 18 feedback sines, wandering | bees, a crowd | together -> scattered |
| CREATURES | FM events, six species | pond, forest | tame -> wild |
| STATIC | noise and impulses into tuned resonators | radio between stations | singing wires -> gravel |
| WIRES | plucked and bowed strings (Karplus-Strong) | wind harp, fence | soft -> bright, buzzing |
| GRAINS | granular cloud | mist, dust | long smears -> dust |
| EROSION | stochastic waveform (Xenakis) | wearing away, healing at a touch | slow wear -> ruin |
| MAGNET | coupled oscillators (Kuramoto) | agreement and falling out | tight -> far apart |
| THROAT | formant pulses | wordless voices | slow -> babbling, croaking |
| CHAOS | cross-feedback FM steered by the logistic map | calm before weather | note -> storm |
| BYTES | bytebeat sums | a broken game console | mellow -> crunchy |
| SKIN | modal, struck | drum, sheet metal | hide -> metal |
| BOWL | beating inharmonic partials, struck and rubbed | singing bowl, bell | pure -> shimmering |
| MOTOR | fired pulses with misfires | engine, old boat | clean -> dirty |
| MODEM | FSK, dual tones, sweeps | machines talking | plain -> tangled |
| FOLD | wavefolding, two stages | bending, West Coast synths | sine -> torn |
| STAIRS | Shepard tones, some up, some down | endless climbing | barely moving -> rushing |
| SCAN | scanned synthesis, 32 masses on springs | something elastic, alive | slow and soft -> tight |
| RULES | cellular automaton read as a wave | codes, insects, looms | slow and dull -> fast and bright |
| PULSAR | pulsar synthesis (Roads), pitch <-> rhythm | heartbeat becoming a note | stays a note -> falls into beats |
| TEAR | hard sync, interruptions | ripping, straining | plain -> ragged |
| ICE | falling chirps, moving groans | frozen lake, deep cold | short, still -> long, leaning |
| ONE BIT | XORed pulse waves | tiny choir, old computer | round -> harsh |
| WHISPER | noise through moving formants | voices through a wall | clear -> breathy |
| GUT | uneven pulses through a moving resonant hole | wet, digesting | dull -> squelching |
| RUST | friction worked out live (stick and slip) | dry hinge, old gate | gentle -> seized |
| SWALLOW | a wave that rereads itself at double speed | eating itself, starting over | slow -> quick |
| ORRERY | four bodies with real gravity, Doppler and FM by distance | planets passing | calm -> violent |
| RAIN | random kicks to twelve damped ringers | drops on many surfaces | ringing -> dry |
| TEETH | click trains whose timing goes wrong and right | chatter becoming a note | locked -> chattering |
| CHOIR OF ONE | Chowning's FM voice, three flawed copies a note | one person, many times | nearly right -> wrong and noticing |
| FEVER | phase distortion playing its own melting tune | illness, wax | mild -> delirious |
| BONE | waveshaped knocks in lopsided rhythms | hollow wood, dry | soft -> hard |
| NERVE | 24 firing cells in a ring, exciting each other | a small mind | sparse, ringing -> storms |
| FOSSIL | Walsh functions, changing over minutes | stone, deep time | slower -> slow |
| TONGUE | source and filter with a fixed 21-word lexicon from the seed | a lost language, words recur | level -> strongly tonal |
| MOTH | noise beaten by wings, with a little glass | soft fluttering | gentle -> frantic |
| TIDEWRACK | shaker model driven by a wave | shells, shingle | few -> many |
| HALO | difference tones: the low note isn't really there | ringing ears, afterwards | faint -> strong |

Noisy ones that turn to mud when stacked: STATIC, CHAOS, BYTES, MOTOR, MODEM, RULES, WHISPER, RUST, TEETH, TIDEWRACK.

## Behaviors (what it does by itself)
TIDES separate slow swells. SLIPS still, then loses its grip. COIN TOSS three coins a note, a beat. CALL + ANSWER phrase, wait, reply.
BREATH in, hold, out, wait. WANDER one note strolls to a pure interval and home. HEART lub-dub, sometimes misses. MEMORY a phrase misremembered.

## Hands (what the panel does)
GARDENER plant notes, buttons are six layers. CONDUCTOR hold keys, buttons are chords. SCULPTOR nature and bend, buttons held for gestures.
GAMBLER everything re-rolls something. STRIKER buttons hit the notes. SLEEPER plants its own notes and changes them.

## Faces (128 x 32)
EYE, SEA (moon, a stone a note), SPECKS, SCRIPT (asemic writing), ORBITS, STRATA (level history), CELLS (Game of Life), CRACKS (heal slowly).

## Ideas not built yet
SHAPESHIFTER (parts slowly turn into other parts while playing), SIX MOODS (hold SELECT, tap a button), WEATHER (a 10-20 minute arc),
love/no marks that teach the dice.

## Room left (HATCHERY 1.6, FIRMSHOP)
Memory: about 26 of 32 KB (WIRES takes 8 of it). Storage is nearly spoken for: check "% of flash" in the build before adding more than a
few. After that, sharing WIRES' memory or replacing the least-loved bodies (keep the numbers!) is the way. Chip limit: 60 %.
Loudness was balanced by measuring, not by ear: believe the owner's ears over the numbers.
