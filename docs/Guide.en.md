# Auralis user guide

## Getting started

A fresh session opens with a 32-second stereo reference made from test oscillators, sweeps and noise. You can examine a preview of the opening segment before playing anything. Lower your headphone or amplifier level before playing test signals.

### Open a recording

1. Press **Ctrl+O** or drop files, folders, CUE sheets or M3U, M3U8 and PLS playlists onto the main window. Click a queue entry to load it. Double-click to play.
2. Open **Live analysis** to see incoming audio. The segment preview shown while stopped covers only a short excerpt. Press **F5** to measure the entire track.
3. In **Offline analysis**, drag across the waveform and choose **Measure selection**. Use **Quality** for the full-track results. Check the selected range before exporting.

### Language and appearance

Press **Ctrl+,** and open **General** in Settings. Choose **English** or **简体中文**. The change applies immediately and persists between sessions. Adjust the theme, accent color, text size and session restore behavior here. **High contrast** increases contrast for text, meter labels, separators and active controls.

**Alt+1** through **Alt+5** switch pages in the main window. **Alt+6**, **Alt+7** and **Alt+8** open Compare, DSP and Measurement in separate windows. Use all three together, including on separate displays. They share the queue, transport, monitoring level and audio engine.

## Library and smart lists

Scan a folder from the library to index its audio. Turn on folder monitoring under **Settings → Library & cache** for incremental rescans. Removing a watched folder keeps the indexed items. Canceling a scan keeps completed batches.

### Search and sort

Use spaces to combine criteria. The query `format:flac rpr>12 clips=0` finds measured FLAC tracks with an RMS percentile range above 12 dB and no full-scale samples. Try `rating>=4 lufs<-14` to find quieter favorites.

Text fields include `artist:`, `album:` and `genre:`. Numeric comparisons accept bpm, lra, plr, psr, drmeter, truepeak, rate, bits, channels, duration, plays, year, crest and kbps. Legacy dr queries still refer to rpr. Use drmeter for DR Meter. Prefix a term with `~` to match its characters in order. A track must have a value for each numeric comparison.

Smart filters include **Missing artwork**, **Missing lyrics**, **Imported lyrics** and **Embedded artwork**. They use the source information in the library. Rescan to refresh external files.

Use the filter button beside the search box to name a query, category, sort key and direction. Opening the smart list evaluates those rules against the latest library. Existing queue entries retain their order.

### Track information and artwork

Select a local song and press **Alt+I**. Song shows credits, album, disc, track and release information. Audio file shows encoding details, streams, tag format, ReplayGain and image properties. All tags lists readable text fields. Missing fields are omitted.

Analysis shows measured levels, dynamics and tempo separately from the original tags. In this tab, choose **Analyze track** for an unmeasured song without interrupting playback or changing the queue. Copy the displayed fields or export JSON.

Use **Ctrl** or **Shift** to select several songs. Click the track count or press **Ctrl+A** to select all filtered tracks. Click the selection count or press **Esc** to clear. Choose **Analyze selected** to measure them. Use the spreadsheet icon in the footer or right-click and choose **Export metadata**. Pick CSV or JSON. With no selection, the footer acts on the filtered list. The format picker shows how many tracks will be saved.

In CSV, rate and channels give the PCM rate and source channel count. dsdRate gives the original DSD bit rate. measuredRate and measuredChannels describe the analysis. tagBpm and tagKey come from the file. bpm and key are estimates. CSV describes the first embedded picture. JSON includes details of all embedded images and readable tags. Review track paths before sharing. Metadata exports omit lyric text and listening history. The library CSV on the Quality page also includes ratings and play counts.

Automatic artwork matching first looks for an image with the same base name as the audio, then for cover, folder or front. Supported extensions include JPG, PNG, JPEG, WebP and BMP. Use **Extract original** to save the selected cover. Click the artwork to switch images when more than one is available. Extraction retains the original image bytes. Artwork selection is a local display preference. Writing tags changes the audio file.

### Likes and matching recordings

Click the heart on a track to add it to Liked songs. Likes and star ratings are independent. To review possible duplicates, select or filter 2 to 4096 local tracks and choose Find matching recordings. The scan compares recordings within two seconds of one another in length. It checks three excerpts for acoustic similarity, polarity and consistent delay. A match at two or more positions qualifies for review. Check versions and paths by ear before organizing them. Scanning and exporting results leave every source file in place.

### Organizing files

Use Ctrl or Shift to select multiple items. Right-click to edit tags, choose artwork or organize files. Saving tags changes the file itself. Review source paths, destinations and conflicts before committing. Copy and move act only on selected audio files. External lyrics, artwork and playlists stay in their original locations. Automatic matching uses the new filename and directory. When you copy a track using Organize, its manually imported lyrics are also copied to an independent library entry. Audio referenced by indexed cue tracks and SACD images are skipped.

## Queue and navigation

### Now Playing

Double-click a library track or use its play button. **Ctrl+O** loads audio silently by default. Click the artwork in the transport or press **Alt+2** for Now Playing. Click the record or press Space to pause or resume. The record stops turning while paused or buffering. Click the title for track information, the artist to browse the library, the album to view its tracks, or the format to see the signal path.

The More menu switches between vinyl and a square sleeve, toggles rotation and the artwork backdrop, and controls automatic expansion. High contrast uses a solid backdrop. Press **V** to switch between lyrics and visualization. Tracks without lyrics show a spectrum by default. Press **V** to switch to a waveform. Both use the current live monitor tap and analysis settings. Stopped playback may show a short preview. Blind trials and direct DSD playback hide the signal display.

Press **F11** for full screen. **Esc** dismisses search, queue or focus mode before returning to the previous workspace. **Ctrl+Alt+2** opens the player workspace with listening history, markers and time selections.

### Albums and playlists

Click the album name or press **A** in Now Playing. You can also choose View album from a library row. The album lists local tracks by disc and track number, including tags such as 2/10. Natural file path order breaks ties. Release IDs and album artist or artist tags help separate same-title releases. Playback skips missing files.

Play album starts at the beginning. Click a track to start there. The previous queue is kept and a playlist with the same sequence is reused. Further playback follows the current mode. Choose sequential playback to hear the album in order. The library also has a Disc / track sort.

Press **Ctrl+D** to add the current track to a playlist or create a new one. You can also right-click a library selection or add the entire album. Existing songs are skipped and adding to another playlist preserves playback. Press **Q** and click the queue name to switch playlists. Switching loads the first song. Press Space to start.

### Queue and transitions

Press **Q** to show the queue and **Ctrl+F** to search by title, artist or album. Play a track, move it, put it next or remove it using the row controls. Click the preview near the end of a track to see the queue. Shuffle cycles through a round and Previous follows listening history. The moon button pauses playback after 10 to 90 minutes or stops at the end of the current track.


The menu beside the queue name creates, renames, switches and exports queues. Use **Play next** to give a track priority over shuffle or repeat. Playback modes include sequential, repeat queue, repeat one and shuffle.

Use **Ctrl+G** to seek by time or sample position. Press **[** to set a start point and **]** to set the end and enable looping. Use the A–B control to leave the loop. Press **M** to label a point or selected range.

The engine predecodes the next local track where the output format allows a continuous handover. Device restarts, exclusive rate changes, streams or encoder padding may interrupt continuity.

Under Settings → General → Track transition, keep gapless playback or pick a 1, 2, 3, 5 or 8 second crossfade. Overlap requires local stereo PCM in shared mode at normal speed and pitch. Track length and prebuffering can shorten or prevent an overlap. Exclusive output, pass-through, A–B loops and comparison listening retain their own paths. After the handoff the new playhead includes time already heard in the overlap.

### Import and synchronize lyrics

Drop a single lyric file onto the window or choose Import lyrics. Supported formats are LRC, TTML, YRC, TXT, SRT and VTT. A manual import is limited to 2 MiB and stored in the local library. Use automatic removes this binding. The player tries matching TTML, YRC, LRC, SRT and VTT files beside the song, then reads embedded lyrics. Unreadable structured files are skipped. Local TTML uses absolute timestamps. YRC must be plain text. Untimed text can be read but has no synchronized scrolling.

Enhanced LRC supports line and word timestamps. A second line at the same time can supply a translation. An empty timed line can mark a break. Press **L** for lyrics only. Adjust size, centering, translations and per-song offset in Lyrics settings. A positive offset shows lyrics earlier. **Ctrl+Up / Down** adjusts by 0.1 seconds within ±30 seconds.

Click a timed line to seek. Manual scrolling suspends tracking for about four seconds. Choose Follow lyrics to return immediately. **Ctrl+Shift+F** searches original lines and translations. Use Up and Down to review matches and Enter to seek. Right-click a line to copy, bookmark or loop it. For a longer loop set A at the first line and B at the last. Clear it in the A–B menu.

### Lyrics and timing

Use the pen button and enter one line per cue. During playback press **Ctrl+Enter** to stamp the current line and advance. **Ctrl+Shift+Enter** inserts a word timestamp at the cursor. Give translations the same timestamp as the original. Preview, undo, redo or revert before saving. The editor uses LRC, so source-specific layout and extra metadata may be lost.

Save lyrics updates the library copy and leaves the audio and companion files untouched. Export LRC saves separate text. Unsaved drafts last for this session and stay with the original track when playback advances.

### Mini player and desktop lyrics

Press **Ctrl+Shift+M** for the mini player or **Ctrl+Shift+L** for desktop lyrics. Hover to change pinning, type size, color and background opacity. Locking lets clicks pass through. Press **Ctrl+Shift+L** in the main window to unlock. The two modes keep their own positions and widths.

## Output and integer PCM

Open **Settings → Audio output** for WASAPI shared, exclusive or installed ASIO drivers. Shared mode follows the Windows mix format. Exclusive mode reserves the device. Check supported rates, bit depths and buffer sizes if negotiation fails. ASIO uses PCM channels provided by the vendor driver.

For a named WASAPI shared device there is an optional 90-second reconnect window. It is off by default. Loss of the device holds the playhead. If enabled, a playing local PCM track can resume on the same endpoint when it returns. Manual pause, stop, track changes, exclusive output, ASIO, direct DSD and comparisons do not trigger this restart. Check hardware volume before reconnecting.

### Check the signal path

Open **Signal path** in the top bar during playback to see the negotiated format and processing stages. The 24-bit and 33-bit SoXR options describe resampler precision. Rate conversion runs only where necessary. Compatible devices can retain 5.1 or 7.1 output.

### Integer pass-through

Select WASAPI exclusive and enable **Prefer integer PCM pass-through**. Use a local stereo integer source at the same rate as an integer output with sufficient bit depth. Bypass DSP and normalization, use normal speed and pitch, unmute and set software gain to 0 dB. **Lower hardware volume first.** The app never raises the gain automatically.

The direct path skips dither. Ineligible sources use the normal floating-point path. Unsupported device formats can stop playback with an error. The indicator describes samples delivered to the driver. Downstream hardware requires separate verification. See DSD and SACD for the separate requirements for DSD passthrough.

## Live meters and docking

Choose the chain input, a specific enabled DSP stage or effect, post-DSP or pre-output. Input taps see decoded audio after any required resampling. Multichannel plots use the main left and right channels. Use the overlay to compare against the input spectrum.

### Arrange meters

Click an instrument title to switch views. Drag the handle next to it. Drop in the middle to merge tabs, on an edge to split, on another title to swap, or outside the workspace to float a window. Use the menu to dock again. **View** offers layout import, export and reset. Workspaces remember their own side panels and primary views.

### Read and export

Scroll to zoom. Right-drag to pan and right-click to reset. **F** freezes all live views. You can also pause one meter. FFT spacing equals sample rate divided by transform size. A longer window resolves closer frequencies over a longer time interval. Smoothing and peak hold affect display only.

The meter menu saves PNG, CSV or JSON. The spectrum also supports SVG. Export locks the frame before the file dialog opens. Frozen plots use the held frame. Heatmap rows use relative time, ending at zero. Scope exports include the recent stereo buffer, Mid and Side. Numeric instruments export all measurements from the same instant.

## Offline ranges

Full-track analysis runs in the background. The waveform and time-frequency chart share a time axis. Changing the window, FFT size, overlap or measurement channel requires fresh analysis. Zooming into STFT triggers local refinement. CQT and Morlet views are computed separately on demand.

### Multi-resolution spectrum and stereo history

The multi-resolution STFT uses three Hann windows centered at the same time. At 48 kHz it uses 16384, 4096 and 1024 samples in the low, middle and high bands with transitions at 250 and 2500 Hz. Use range measurements for precise integrated energy. Correlation and width show how the stereo image changes over time. The phase histogram uses 5° energy-weighted bins. Take care with correlation in very quiet passages.

### Measure a frequency range

1. Drag a time selection on the waveform or use the exact selection dialog.
2. Switch to STFT and Shift-drag a rectangle. You can also use the box selection button or enter lower and upper limits. Focus the frequency axis for a closer view.
3. Choose **Measure selection**. Read band energy share and band RMS. Moving only the frequency boundaries reuses the accumulated power spectrum.

Band share integrates the Welch power spectrum across the requested frequency interval. Loudness and clipping still use the full bandwidth of the chosen time range. Audio export trims by time. Frequency selection has no filtering effect on the rendered audio.

### Multiple ranges

Mark each range, then open **Analysis → Marked ranges** for separate measurements and a combined report. Point markers are for navigation. Use **Measurement snapshot** to compare a stored baseline with current readings.

## Quality metrics

### Diagnostics and time ranges

Press **F5**, then open Quality → Diagnostics. An empty query shows findings such as full-scale samples, silence and phase issues. Try “all bass rises”, “1-3 s RMS above -24 dBFS” or “2-4 s 900-1100 Hz > -12 dBFS”. Review the parsed time, frequency, threshold and units. Select a result to inspect its offline range.

Keyword and numeric filters use existing measurements. A bass transient alone cannot identify the instrument. A custom band uses approximate peak values in the multi-resolution display cells. Use selection measurements for integrated band RMS. Narrow the time range if a list is truncated. HTML, PDF, CSV and JSON reports include diagnostic evidence.

### Loudness and dynamics

**LUFS-I, LUFS-M, LUFS-S, LRA and True Peak** use libebur128. Momentary and short-term windows span about 400 ms and 3 s. Very short or quiet material can lack a valid reading. True Peak in dBTP includes estimated intersample peaks.

**RMS Percentile Range** is P95 minus P10 of the 100 ms RMS blocks above the silence threshold, in dB. The noise floor estimate uses P05 of the same distribution. LRA uses the gated short-term loudness distribution in EBU Tech 3342 and is expressed in LU.

**Crest Factor** is the dB difference between sample peak and overall RMS. **PLR** subtracts integrated loudness from True Peak for the entire range. **PSR** subtracts short-term loudness from True Peak within the same rolling three seconds, every 100 ms. Quality shows the lowest valid PSR and its time. The offline chart shows the series.

**DR Meter · Auralis 3 s v1** operates on complete, non-overlapping three-second blocks per channel. Average the mean square of the loudest 20 percent of blocks, rounding the count up. Multiply the mean by two and take its square root for a sine-calibrated RMS. Take the dB ratio of the second highest block sample peak to this RMS, then average valid channel readings in dB. At least two blocks with signal are required. Other DR meters can use different rules.

Open **Help → Accuracy results** to inspect and copy the recorded results. Choose **Full report** to see the signed error distributions and tolerances in your browser. Expand cases or export the filtered data as CSV. The report works offline.

**Full scale and silence** count full-scale samples across measured channels. Consecutive events and True Peak help locate potential overloads. Silence events require at least 200 ms of continuous low-level audio. The threshold affects silence and RMS Percentile Range.

**Bandwidth and provenance** include a quantization estimate on a 24-bit grid. Dither, floating-point processing and lossy coding can affect it. Instrumentation, microphone response or deliberate mastering can all produce sharp high-frequency cutoffs. Treat transcode, upsampling and compression warnings as clues.

**Music features** include tempo, key, chords, pitch and structure estimated by signal processing. Dense mixes or percussion can give ambiguous results. Duplicate candidates use title and duration. Library similarity uses MFCC and other descriptors. Press Ctrl+K for a separate CLAP or MERT search.

## Multichannel and spatial analysis

Open **Alt+5 → Spatial** after analyzing a track or selection. Examine channel energy, pairwise correlation, the matrix, octave-band levels and the energy trajectory across 2–24 decoded channels. Use the level and content together to interpret a highly correlated pair.

Speaker positions use the declared layout when available. An inferred layout is marked. Direction, surround and height shares describe signal energy and omit your physical listening environment. For first-order four-channel AmbiX choose ACN / SN3D with W, Y, Z, X channel order. Keep ordinary quadraphonic sources in speaker mode.

### External analyzers

In **Alt+5 → Plug-ins**, run Windowed dynamics with a window and an activity threshold. To use another analyzer, review its executable and local manifest. An analyzer receives the source PCM and runs with your user privileges. Use trusted code only. The included SDK contains an example, a public header and the protocol specification.

## Alignment, null and ABX

Assign seekable recordings to A and B from files or the queue. Place the reference anchor near a shared transient. Automatic alignment uses cross-correlation within up to three seconds either way. Try a manual B offset for different introductions or weak matches. Positive offset reads later samples from B.

Use Fixed delay for copies recorded against the same sample clock. Try Linear drift first for separate recorders. Positive ppm advances the read position in B progressively. At 100 ppm the difference grows to about 60 ms after ten minutes. Nonlinear drift fits a smooth map between accepted anchors to follow changing speed. Edits, single tones, silence or repetitive patterns can make alignment ambiguous.

Check accepted anchors, the linear fit error and the actual mode in Time drift. Insufficient evidence can cause a fallback to fixed delay. Turn off automatic alignment to enter the B offset in milliseconds and clock error in ppm. The number of decimal places displayed does not guarantee corresponding accuracy on every source.

Detect only leaves polarity unchanged. Auto-correct flips both B channels if polarity inversion is detected. Inspect channel correlations separately if just one channel is inverted. Click Compare to apply parameter changes.

Loudness matching attenuates the louder source. It uses indexed full-track LUFS when available for both tracks, otherwise a reference excerpt. The comparison runs on the overlapping interval at a common rate capped at 192 kHz.

A, B, X and difference monitoring share a timeline. Listening switches use a short 5 ms transition. The numerical null uses aligned, level-adjusted A minus B. Fractional delay, clock drift, phase and resampling can all contribute to a residual.

### Phase, delay and residuals

Phase is relative to A and group delay is in milliseconds. Use high-coherence bands for interpretation. Weak or incoherent bins can have no delay or phase value. Fast phase changes can wrap. Select the comparison FFT size and run Compare again. Periodic Hann windows use 75% overlap with leading and trailing partial windows. A third-octave band spanning fewer than three bins has limited resolution.

Residual over time shows interval RMS and peak plus the absolute frame and channel of the largest error. Export the comparison and trial JSON, aligned A or B, or the A minus B residual. These stereo float32 WAV files use the measured overlap, polarity, timing and gains with no extra normalization. Lower the playback level before listening because the residual may exceed 0 dBFS.

### Perceptual estimates

A is the reference and B is the test. In PEAQ select Basic, Advanced, both models or Off and set the SPL of a full-scale sine, then run Compare. Both pairs are converted to a common 48 kHz grid. Basic uses eleven model output variables and Advanced uses five. DI is the distortion index. ODG near zero indicates a small predicted impairment and −4 corresponds to very annoying. The neural estimate can slightly exceed these nominal anchors.

GstPEAQ is a research estimate. Upstream reports that its results fall outside some ITU-R BS.1387-1 conformance tolerances. It does not provide certification or a subjective MOS. Less than a second of overlap, silent inputs and incomplete model outputs can prevent a grade. Auditory masking separately estimates noise-to-mask ratio, above-mask fraction and weighted log spectral distance by Bark band.

### Versions and clocks

Select versions of the same recording in the library or use a queue with 2 to 65 local tracks. Open Compare → Versions & clocks and confirm the first item as the reference. Rank by null depth, noise-to-mask ratio or weighted spectral distance. Weak alignments, short overlaps and missing readings are excluded. Export JSON or CSV, or load a candidate for closer A/B inspection. A rank applies only to the chosen metric.

Review anchor coverage, local drift and linear trends. Ppm indicates parts per million in relative clock rate. A 95% interval is conditional on the fitted model and accepted anchors. It cannot cover all hardware errors. This compares existing recordings and does not lock live devices together. The masking timeline locates the strongest predicted errors in time and frequency.

### Blind listening

In each blind round X is randomly assigned to A or B and plots are hidden. Listen as needed before answering. The one-sided binomial probability gives the chance of at least this many correct answers under fair guessing. Decide on the trial count in advance and keep all submitted rounds. The displayed significance threshold is 0.05. The 95% Wilson interval estimates your correct-answer rate. It does not describe the probability of the two recordings being identical.

## DSP and plug-ins

The chain starts bypassed. Use **Ctrl+B** to toggle global bypass. Select a module, adjust it and enable it. Drag to reorder. Allow preamp headroom for EQ boosts. Use the post-DSP and pre-output taps to inspect results.

The rack includes 10, 15 and 31-band graphic EQ, parametric EQ, IIR and FIR filters, partitioned convolution, gate, compressor, expander, stereo matrix, crossfeed, delay, polarity and limiting. The convolution processor accepts up to 65,536 taps.

### VST3 and CLAP

Press **Alt+7**, choose the plug-in module and load a trusted x64 effect or scan a folder. A scan inspects up to 256 modules. Chain up to eight VST3 or CLAP effects in any order. Select a slot to bypass, move, remove or reload it. Enable the module and turn off global bypass.

Each slot runs in its own process with your user permissions. On a live failure, the slot falls back to delayed dry audio while a worker attempts to restore its parameters and last captured state. A warmed-up replacement fades in. Recovery is limited to one attempt in 30 seconds and three recoveries per instance. Repeated failures leave the slot bypassed. Reload it after addressing the cause. Review plug-in paths and authorize the plug-ins again when reopening projects. The stopped preview skips external effects. Play audio and select the post-DSP tap to inspect their output.

The generic controls cover up to 512 parameters. Choose **Capture plugin state** to read the internal state of a compatible plug-in, up to 2 MiB per slot. Automation interpolates linearly between source timeline points. Each effect accepts up to 32 lanes and 256 points per lane. Each processing step spans at most 256 frames.

Delay compensation uses the latency reported by each effect. A Float32 main bus can have up to eight channels. Stereo effects process the front pair and delay the remaining channels to match. Rendering trims the accumulated delay at the start and flushes the tail. Native editors, MIDI instruments and multiple buses are outside this host's scope.

A latency change updates the live report. If latency changes partway through an offline render, the job stops to prevent a shifted file. Wait for the plug-in settings to settle before rendering.

### Performance and parameter envelopes

Enable Performance in the DSP window. During playback check each node's median and P95 execution time, share of the audio period, input and output peaks and RMS. Plug-in latency in samples is separate from processing time. Thread CPU excludes external plug-in processes. Supply interruptions, device overruns and missed meter blocks have separate counters. The device clock estimate is relative to the system timer and sensitive to scheduling jitter. Reset or export the profile as JSON.

Choose an envelope lane and enable the matching module. Drag points or enter source time and value. Each lane supports up to 256 points. Values interpolate linearly per sample and hold beyond the endpoints. Seeks and speed changes use source time. Clear a lane to restore its static parameter. Chain presets retain envelopes. A/B snapshots last for the current session.

### Synchronized nodes

In DSP choose node analysis. Use the start, selection, playhead or a custom start for up to 600 seconds. A single pass captures enabled modules and effect slots, compensating cumulative reported plug-in latency. Intentional channel delays and filter phase remain. Global bypass yields only source and output. Multichannel processing supports up to eight channels.

Gain, residual and similarity use the original input as reference. Overlay mean spectra or RMS timelines for any two stages. Changing the chain marks the stored report stale. Measure again before exporting. External effects require local trust.

Select two active nodes and a channel to compare gain, residual, phase and coherence after compensating for differences in reported plug-in latency. For a known test tone, enter its frequency to measure distortion over the first three seconds, up to 384000 frames. Music, noise and low-coherence passages are unsuitable for tone measurements.

## Inputs and streams

Open **Tools → Inputs & loopback** to analyze a microphone, line input, ASIO input or WASAPI system loopback. Capture feeds the analysis path without sending the signal back to the speakers. Check Windows microphone permissions if necessary.

### Receive external audio

Press **Ctrl+U** for network audio. Automatic detection suits HTTP(S) and radio. To receive raw PCM from SDRX or a similar sender, match its protocol, sample rate and channel count. Raw PCM uses signed 16-bit little-endian samples. An example listener address is `udp://0.0.0.0:7355`.

RTP L16 and L24 use network byte order. Choose mono or stereo with a listener such as `rtp://0.0.0.0:5004`. L16 accepts static payloads 10 and 11 or dynamic payloads 96 through 127. L24 requires dynamic payloads 96 through 127. Match the sender's sample rate and channel count. The display tracks received, missing, late and malformed packets and jitter. Gaps are filled with silence.

More prebuffering absorbs extra jitter at the cost of startup delay. The local queue time excludes upstream latency. Stream addresses may appear in local sessions and projects. Omit credentials.

## Signals and measurement

Use a generated reference or a local recording. Lower volume before playing a tone, impulse or sweep. A generator measurement describes the digital signal. Measuring hardware or a room requires a recording of its actual response.

### Distortion

Enter the known excitation frequency and set the highest harmonic between 2 and 32. Components above Nyquist are omitted. The fit includes DC, fundamentals and harmonics. Two-tone measurements also use sum, difference and third-order products. Inspect the usable duration and component separation before interpreting a reading. Musical harmonics confound these tests.

THD compares harmonics to the fundamental. THD+N includes in-band residual noise and distortion after removing DC and the fundamental. SINAD compares signal to noise plus distortion. Keep the fundamental inside the selected band. In-band and full-band SINAD can differ substantially. Match excitation, level, bandwidth and sample rate when comparing equipment.

### Impulse and transfer

Impulse mode shows arrival time, energy decay and ETC. Limited decay range prevents a reliable RT60 extrapolation. In two-channel transfer mode use left as reference and right as response to inspect magnitude, phase, group delay and correlation lag. SPL conversion requires a known reference and fixed gain. Recalibrate after changing microphone or preamp settings.

## Room measurement and correction

### Acquire an impulse response

For an existing IR, load the recording, choose Impulse, and include the entire decay. Confirm direct arrival and enter a manual arrival in milliseconds if needed. If the left channel contains a broadband reference and the right channel a synchronous recording, choose Reference sweep → IR. Allow enough time for the response tail.

Room sweep uses a 48 kHz exponential sine sweep from 20 Hz to 20 kHz. In Recorded sweep mode export the stereo excitation WAV with two timing pilots. Record the full playback externally. Open the recording and match the original level, sweep length and tail length. Start before the first pilot. Auralis estimates clock skew from the two pilots and corrects it before deconvolution.

For live measurement, stop playback, leave comparison and use PCM with shared WASAPI devices. Disable direct microphone monitoring, automatic gain and enhancements. Lower the hardware volume and measure one speaker at a time. Choose Play & capture. Confirm the selected input channel, devices and OUT level before clicking Play & measure. The countdown lasts two seconds. Stop, mute, cancel or close the measurement window to abort. Auralis does not monitor the microphone back to the speakers.

Export the IR as a mono float32 WAV. The sweep IR includes 50 ms of pre-roll, excluded from its transfer phase reference. Timing is relative to the synchronization pilot. Do not treat it as absolute propagation time. Export before replacing the result or exiting, as the raw samples are kept only in the current process.

### Read the decay

Schroeder integration produces the energy decay curve. ETC shows direct and reflected energy. EDT uses 0 to −10 dB, T20 uses −5 to −25 dB, T30 uses −5 to −35 dB. All extrapolate the fitted slope to 60 dB. RT60 uses valid T30 first, then T20. For a missing value check the observed interval, usable dynamic range, background and R². A short tail or isolated reflections may not support reverberation time estimation.

C50 and C80 compare early and late energy with boundaries at 50 and 80 ms. D50 is the fraction in the first 50 ms. Ts is the energy centroid in time. Inspect octave decay and the waterfall for sustained narrow bands. Excess phase is relative to the minimum-phase response inferred from magnitude and can include propagation delay.

Enter room dimensions and air temperature to compare measured low-frequency peaks against predicted axial, tangential and oblique modes. The rectangular model omits openings, absorption and irregular walls. For a deep cancellation, investigate placement first.

### Microphone and headphone correction

Interface loopback and microphone calibration curves can be applied independently or together. Use a broadband two-channel measurement with reference and loopback signals to export a CSV relative to 1 kHz. Load it as the interface curve and verify the covered frequency range and sign. Reports keep the raw response and both adjustments. Avoid applying the same compensation twice.

Microphone calibration accepts frequency in Hz and relative level in dB. Choose Subtract response for a measured microphone response, or Add correction for a supplied compensation. Only in-band magnitude and the equalizer fit change. The raw IR, decay, phase and SPL calibration are preserved.

Choose Response file to use the previous measurement or import a measured and optional target curve. CSV, TSV, TXT, FRD and CAL files use Hz and dB as the first two columns. Include at least eight distinct frequencies over an octave. Use a target consistent with your headphone measurement fixture. With no target file, the default is flat plus the chosen tilt.

Room correction defaults to cuts below 500 Hz. Adjust the upper limit, boost per band, target tilt and filter count. Inspect the predicted deviation, recommended preamp and up to 16 filters. Apply PEQ replaces the current parametric EQ and preserves master bypass. One undo is available. Verify the actual response at several listening positions after applying corrections.

## Reports and rendering

The Analysis menu exports track reports, spectra and live snapshots. Selections and marked ranges have separate reports. Use HTML or PDF for reading, CSV or JSON for calculations and SVG for vector spectra. Batch analysis processes the queue or the filtered library.

**Ctrl+S** saves an .auralis project with media references, queues, markers, parameters, layouts and available measurement snapshots. Keep the original media. Unavailable paths are skipped when moving between computers. Local devices, monitor volume and language stay under your control.

**Ctrl+E** renders a track or selection to stereo WAV, FLAC, ALAC, AAC, MP3, Opus or Ogg Vorbis. Speed and pitch apply. DSP is optional. Monitor volume and playback normalization are excluded. Basic tags are copied except for WAV. Try lossless output first to evaluate processing.

The cache, log and library live under the local application data directory. Clearing cached results keeps media, queues and the library index. Press F5 if another program modified a source while retaining its size and modification time.

## Keyboard shortcuts

**Alt+2** opens Now Playing. **Ctrl+Alt+2** opens the player workspace. In Now Playing, **L** focuses lyrics, **V** switches visualizations, **Q** toggles the queue, **Ctrl+F** searches the queue and **Ctrl+Shift+F** searches lyrics. **Ctrl+Shift+M** opens the mini player and **Ctrl+Shift+L** opens or unlocks desktop lyrics.

**Ctrl+O** opens files. **Ctrl+Shift+O** adds a folder. **Ctrl+U** opens a stream.

**Space** plays or pauses. **S** stops. **Left** and **Right** seek by five seconds. **Ctrl+Left** and **Ctrl+Right** change tracks. **Ctrl+G** opens precise positioning.

**[** sets the loop start. **]** sets the end and starts looping. **M** adds a marker.

**Alt+1** through **Alt+5** switch main pages. **Alt+6**, **Alt+7** and **Alt+8** open Compare, DSP and Measurement. **Alt+I** opens Track information. **Ctrl+K** opens local AI. **Ctrl+1** and **Ctrl+2** toggle the sidebars. **F11** toggles full screen.

**F** freezes live views. **F5** reruns the full analysis. **Ctrl+B** toggles DSP bypass. **Ctrl+E** renders audio. **Ctrl+S** saves a project.

**Ctrl+,** opens Settings. **F1** opens this guide. **Esc** dismisses dialogs or leaves full screen.

When global keys are enabled, use Ctrl+Alt with Space, Left, Right or Down for play/pause, previous, next or stop.

## Troubleshooting

**No sound** Check Signal path, mute, monitor gain and the selected Windows endpoint. For failed exclusive negotiation, close competing apps or switch to shared output. The ASIO driver must be x64.

**Clicks or interruptions** Open **Settings → Diagnostics** to inspect underruns, driver buffers and decoded audio ahead. Increase the buffer, bypass costly effects or reduce parallel batch workers.

**Slow plots** Compare meter compute time, refresh interval and dropped analysis blocks. Reduce FFT size, frame rate or the number of visible meters. Output underruns and dropped analysis blocks have separate counters.

**Missing readings** Check for pending jobs, insufficient selection duration or a reference signal unsuitable for the requested measurement. Numeric smart lists require corresponding analysis results. Diagnostics can reveal the application log.

## Local AI

Press **Ctrl+K** or right-click a local track in the library. The models in the models directory run on this computer. Automatic mode selects CUDA, DirectML or CPU per model and available hardware. CUDA requires the matching CUDA 13 add-on and a compatible NVIDIA driver. Quantized models such as Whisper run on the CPU. Inspect the completed job for its actual backend, runtime and any fallback.

Open Inference resources and queue to set the memory budget, model precision and block size. Zero MiB selects automatic budgeting. Driver allocations can briefly exceed the observed budget. Up to 24 jobs can wait for one active inference worker. Pause, resume, cancel or promote a waiting task. An active block may need time to finish. Revisit up to ten recent results in this session.

Quality → Diagnostics can display CLAP tags and instrument candidates, RMVPE pitch, Basic Pitch notes and Whisper segments already computed for the same track. Check the source and time span, then compare the evidence with energy, spectrum and dynamics. A whole-track tag alone cannot locate a specific event. Diagnostic queries do not launch inference.

### Text, similarity and labels

Describe a sound in English or Chinese and press Enter. The first search builds CLAP features for available local tracks. Choose **Update index** to process missing tracks in advance or **Indexed only** to skip them. Double-click a result to play. Row actions include queueing, similarity search and separation.

Similar music supports independent CLAP and MERT indexes. Clearing one index keeps your files, library and measurement reports. Scores are cosine similarities, can be negative and are best compared within one search. Labels are ranked from a fixed vocabulary. Click a label to put its description into the search box. The app leaves file tags untouched.

### Stem separation

Use HTDemucs for vocals and accompaniment, or drums, bass, other and vocals. BS-RoFormer produces two stems. It can select a 2, 4 or 8 second context based on available RAM and GPU memory. Mixed FP16 is available on GPU. CPU uses quantized weights and floating-point activations. Increase overlap from 5% up to 75% at the cost of more inference work. Choose the full track or a time selection from Offline analysis, browse to a destination and choose **Separate**. Audition the stems or append them to the queue. Output goes into a new subfolder as stereo 44.1 kHz 32-bit floating-point WAV.

### Notes, pitch and transcription

**Basic Pitch** offers a note threshold and minimum duration. MIDI places the start of the chosen range at zero and uses a fixed 120 BPM clock to preserve physical time. CSV includes both source and selection-relative times.

**RMVPE** estimates vocal pitch every 10 ms. Scroll to zoom and move the pointer to inspect pitch and salience. CSV indicates voiced frames. Instruments in a dense mix can influence the estimate.

**Whisper** supports automatic or manual language selection. Correct each line and its timing, then export LRC, SRT, VTT or TXT. Confirm to use the draft as lyrics and replace the manual binding for the source track. For songs, try separating vocals first. Singing, noise and silence can cause errors or omissions.

HTDemucs and MERT weights are licensed under CC BY-NC 4.0 for noncommercial use only. Check your rights to use both the source and any output.

## AI control and MCP

Open Settings → AI control · MCP and copy the desktop or independent configuration into an MCP client with stdio support. Enable local connections to control this desktop. Applications running as the same Windows user can read library metadata, selections and PCM samples. Your AI client may send data to its provider. Use only trusted clients.

Import, export, DSP edits, playback, capture and external analyzers have separate session grants. Independent mode uses a separate library, allows local imports, exports and DSP edits, and disables playback and capture. Files are created in MCP Exports in the corresponding data directory. Disable the desktop switch to disconnect clients.

Ask your assistant to call auralis_status, import audio, wait for the job and interpret measured results by frequency band. The docs/MCP.md file describes all 31 tools. The mcp folder contains configuration examples and an optional Python client.

## Updates and incident reports

Settings → About checks stable releases of huskyyy177/Auralis on GitHub manually or once per day if enabled. You choose when to download and install them. Independent analysis mode does not check for updates.

Settings → Diagnostics lists up to 20 local incident reports. They contain time, version, component, exception code and available module offsets. They omit the library, audio and memory dumps. No automatic uploads occur. Review the content before sharing.

## DSD and SACD

Open DSF, DSDIFF and readable, unencrypted SACD ISO files with **Open audio**. Tracks in stereo and multichannel areas appear separately. DSD64, 128, 256 and 512 are supported. Some DST segmentation layouts may be incompatible.

### Convert to PCM

Use the default PCM path for ordinary audio devices. In **Settings → DSD / SACD** choose 88.2, 176.4 or 352.8 kHz and a low-pass cutoff of 30, 40, 50 or 70 kHz. The effective cutoff is capped at 38 percent of the conversion rate. Gain ranges from −6 to +6 dB. Offline analysis, comparisons and rendering use PCM.

### Passthrough to a compatible DAC

**Lower the hardware volume first.** An incompatible device can emit loud noise. Check the DAC and driver documentation for mode, connection, rate and channel support.

1. In Audio output select a specific device. DoP requires two-channel WASAPI exclusive output with a 24-bit or 32-bit integer container at the DSD bit rate divided by 16. Native DSD requires an ASIO driver that can negotiate DSD mode.
2. Confirm support and enable the matching mode in DSD / SACD. This choice lasts for the current session only. Unsupported rates or devices stop playback.
3. Passthrough bypasses software gain, speed adjustments, DSP and live meters. Mute remains available. Adjust volume on the DAC and check its mode display. Choose **Convert to PCM** to restore normal processing.
