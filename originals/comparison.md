# parley compared with the originals

## Moonshine

`originals/compare.py` wrote what Moonshine's own Python hears in `beckett.wav`, `two_cities.wav` and `two_cities_16k.wav`,
with the medium streaming English model and word times on. The test `the same words at the same times as Moonshine's Python`
passed: the same words, and every word start and end within 0.05 s.

## NeMo

Not compared. The original Parakeet is NeMo in Python, which is not installed here and needs a download of several GB.

The scripts in `originals/` were not run again: no original source has changed since the baseline.

## Test names in sppr03t.md

The ledger names 151 Blood tests. Many were merged under other names. Each ledger name with no test of its own is listed here.

| Name in the ledger | Blood test that checks it |
|---|---|
| STT dependency manifest is valid JSON with groups | the files of each part are listed by the real library |
| download g2p assets | the files of each part are listed by the real library |
| download tts assets zipvoice fetches model files | the files of each part are listed by the real library |
| embedding dependency manifest points at the all-in-one embedding model | the files of each part are listed by the real library |
| the en_us dependency manifest lists the kokoro model + voice | the files of each part are listed by the real library |
| downloadManifest falls back to joining base_url + name when url is absent | a file without a url is fetched from the base url and its name |
| invalid manifest JSON throws a MoonshineDownloadError | a list that is not JSON, or names a file outside the folder, is refused |
| cached files still reach full progress | models.tracker spans several groups, and every file is reported |
| manifest group reports every file | models.tracker spans several groups, and every file is reported |
| progress never goes backwards while a manifest downloads | models.tracker spans several groups, and every file is reported |
| a non-OK response surfaces as MoonshineDownloadError with the status | the tests of parley.web, which check refused answers, sizes and checksums |
| downloadManifest rejects when a downloaded file has the wrong size | the tests of parley.web, which check refused answers, sizes and checksums |
| a recording shorter than the clip yields no clip | silence, and a recording shorter than the clip, yield no clip |
| silence yields no clip | silence, and a recording shorter than the clip, yield no clip |
| speech yields a four second clip | speech after silence is found |
| speech-clip-test | speech after silence is found |
| clone from a voice clone uses its audio | a copied voice replaces the name, is built from memory and is told the transcript |
| clone from samples builds from memory | a copied voice replaces the name, is built from memory and is told the transcript |
| voice and cloning are mutually exclusive | a copied voice replaces the name, is built from memory and is told the transcript |
| empty audio is ignored | empty audio yields no transcript lines |
| ForceUpdate insists, so stopping still flushes the last line | stopping still flushes however long the last pass took |
| a held-back call returns the last transcript rather than nothing | one freak pass does not leave the transcript silent behind it |
| an update interval of zero keeps the old pass-per-call behaviour | the interval is measured in audio, and an interval of zero passes on every call |
| the interval is measured in audio, not in calls or wall clock | the interval is measured in audio, and an interval of zero passes on every call |
| changing text on an existing line emits LineTextChanged | a brand new line emits exactly one LineStarted, and changes and completion follow once |
| completion emits LineCompleted exactly once | a brand new line emits exactly one LineStarted, and changes and completion follow once |
| holding back does not repeat events for lines already announced | a brand new line emits exactly one LineStarted, and changes and completion follow once |
| unchanged text does not re-emit textChanged | a brand new line emits exactly one LineStarted, and changes and completion follow once |
| lines whose ids differ below double precision stay distinct | multiple lines start independently, even with ids that differ below double precision |
| multiple lines each start independently | multiple lines start independently, even with ids that differ below double precision |
| streaming emits line events and recovers the phrases | a stream hears the whole clip in passes the size a loaded machine would need |
| batch transcript lines carry well-formed timing/text | batch transcript lines carry well-formed timing and text |
| transcriber-test | transcriber transcribes bundled audio |
| embedding backend matches transcribed command | closest gives the option nearest in meaning, and find the line |
| embeds text and scores the closest phrase | closest gives the option nearest in meaning, and find the line |
| text-embedder unit tests | closest gives the option nearest in meaning, and find the line |
| diarization finds two speakers on endgame clip | two people in one recording are told apart |
| spelling-fusion: matcher classifies command words | spelling: stop, clear and undo words, and what is allowed |
| onHeard and onSaid see both sides of the conversation | a recorded answer after a spoken question returns its text |
| a failing say stream source is reported not raised | a streamed reply is closed even when the producer fails |
| a streamed reply is stopped even when the producer raises | a streamed reply is closed even when the producer fails |
| say stream outside a flow speaks as one utterance | say stream pushes text into the synthesizer, and empty pieces are not passed on |
| say stream pushes text into the synthesizer not the handle | say stream pushes text into the synthesizer, and empty pieces are not passed on |
| say stream speaks the pieces a flow yields | say stream pushes text into the synthesizer, and empty pieces are not passed on |
| stream can be given the whole reply | say stream pushes text into the synthesizer, and empty pieces are not passed on |
| stream consumes an iterable of pieces | say stream pushes text into the synthesizer, and empty pieces are not passed on |
| streaming yields chunks that cover the pushed text | say stream pushes text into the synthesizer, and empty pieces are not passed on |
| a streamed reply after a cancelled one is spoken in full | a whole reply gives the same audio as synthesize, and a reply after a cancelled one is spoken in full |
| streaming a whole string delivers the same audio as synthesize | a whole reply gives the same audio as synthesize, and a reply after a cancelled one is spoken in full |
| streaming ends once input ends and the queue drains | a whole reply gives the same audio as synthesize, and a reply after a cancelled one is spoken in full |
| cancel drops what was queued | a played reply is spoken as it comes, and closing it stops the sound |
| is talking covers an utterance being played | a played reply is spoken as it comes, and closing it stops the sound |
| leaving the loop early abandons the rest of the reply | a played reply is spoken as it comes, and closing it stops the sound |
| stop discards queued utterances | a played reply is spoken as it comes, and closing it stops the sound |
| a sentence that merely contains a built-in phrase still reaches otherwise | listen_for gives nothing for other speech, which listen still has |
| an utterance matching no trigger is ignored when idle | listen_for gives nothing for other speech, which listen still has |
| otherwise receives speech that matched nothing | listen_for gives nothing for other speech, which listen still has |
| the built in globals do not claim speech outside a flow | without stop phrases cancel is an answer, and a sentence that holds one is ordinary |
| longer text produces at least as many samples | longer text gives more sound, speed shortens it, samples are in range, and each call stands alone |

## Not checked by any Blood test

| Name in the ledger | Why |
|---|---|
| saying again after stop still queues | parley has no queue of utterances: a reply is closed and a new one opened |
| stop leaves nothing owed even if an utterance arrives mid stop | parley has no queue of utterances: a reply is closed and a new one opened |
| stop leaves the synthesizer ready for another streamed reply | parley has no queue of utterances: a reply is closed and a new one opened |
| is talking covers an utterance being synthesized | parley has no queue of utterances: a reply is closed and a new one opened |
| synthesize during a streamed reply reports it is busy | parley has no queue of utterances: a reply is closed and a new one opened |
| otherwise does not see triggers or answers | parley has no registry of handlers: a conversation is ordinary code |
| otherwise handlers see utterances in the order they were spoken | parley has no registry of handlers: a conversation is ordinary code |
| registering a built in phrase with always makes it live | parley has no registry of handlers: a conversation is ordinary code |
| a cap the passage cannot exceed changes nothing | not written |
| close releases the synthesizer | not written |
| clone from an unfinished voice clone says to wait | not written |
