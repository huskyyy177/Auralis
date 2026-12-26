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

### Organizing files

Use Ctrl or Shift to select multiple items. Right-click to edit tags, choose artwork or organize files. Saving tags changes the file itself. Review source paths, destinations and conflicts before committing. Copy and move act only on selected audio files. External lyrics, artwork and playlists stay in their original locations. Automatic matching uses the new filename and directory. When you copy a track using Organize, its manually imported lyrics are also copied to an independent library entry. Audio referenced by indexed cue tracks and SACD images are skipped.

## Queue and navigation

The menu beside the queue name creates, renames, switches and exports queues. Use **Play next** to give a track priority over shuffle or repeat. Playback modes include sequential, repeat queue, repeat one and shuffle.

Use **Ctrl+G** to seek by time or sample position. Press **[** to set a start point and **]** to set the end and enable looping. Use the A–B control to leave the loop. Press **M** to label a point or selected range.

The engine predecodes the next local track where the output format allows a continuous handover. Device restarts, exclusive rate changes, streams or encoder padding may interrupt continuity.

### Import and synchronize lyrics

Press **Alt+2**, choose **Import lyrics** or drop one LRC, TXT, SRT or VTT file onto the main window. The file size limit is 2 MiB. Track information also has a Lyrics button. The local library stores a copy of the imported text for that song.

**Use automatic** removes the manual binding. The player looks beside the song for a matching LRC, SRT or VTT file, in that order, then reads embedded lyrics. Enhanced LRC supports word timing. Untimed TXT appears line by line. Click a timed line to seek. The offset spans ±30 seconds. A positive value brings the text forward.

## Output and integer PCM

Open **Settings → Audio output** for WASAPI shared, exclusive or installed ASIO drivers. Shared mode follows the Windows mix format. Exclusive mode reserves the device. Check supported rates, bit depths and buffer sizes if negotiation fails. ASIO uses PCM channels provided by the vendor driver.

### Check the signal path

Open **Signal path** in the top bar during playback to see the negotiated format and processing stages. The 24-bit and 33-bit SoXR options describe resampler precision. Rate conversion runs only where necessary. Compatible devices can retain 5.1 or 7.1 output.

### Integer pass-through

Select WASAPI exclusive and enable **Prefer integer PCM pass-through**. Use a local stereo integer source at the same rate as an integer output with sufficient bit depth. Bypass DSP and normalization, use normal speed and pitch, unmute and set software gain to 0 dB. **Lower hardware volume first.** The app never raises the gain automatically.

The direct path skips dither. Ineligible sources use the normal floating-point path. Unsupported device formats can stop playback with an error. The indicator describes samples delivered to the driver. Downstream hardware requires separate verification. See DSD and SACD for the separate requirements for DSD passthrough.

## Live meters and docking

Choose the input to the processing chain, post-DSP or pre-output tap. Input taps see decoded audio after any required resampling. Multichannel plots use the main left and right channels. Use the overlay to compare against the input spectrum.

### Arrange meters

Click an instrument title to switch views. Drag the handle next to it. Drop in the middle to merge tabs, on an edge to split, on another title to swap, or outside the workspace to float a window. Use the menu to dock again. **View** offers layout import, export and reset. Workspaces remember their own side panels and primary views.

### Read and export

Scroll to zoom. Right-drag to pan and right-click to reset. **F** freezes all live views. You can also pause one meter. FFT spacing equals sample rate divided by transform size. A longer window resolves closer frequencies over a longer time interval. Smoothing and peak hold affect display only.

The meter menu saves PNG, CSV or JSON. The spectrum also supports SVG. Export locks the frame before the file dialog opens. Frozen plots use the held frame. Heatmap rows use relative time, ending at zero. Scope exports include the recent stereo buffer, Mid and Side. Numeric instruments export all measurements from the same instant.

## Offline ranges

Full-track analysis runs in the background. The waveform and time-frequency chart share a time axis. Changing the window, FFT size, overlap or measurement channel requires fresh analysis. Zooming into STFT triggers local refinement. CQT and Morlet views are computed separately on demand.

### Measure a frequency range

1. Drag a time selection on the waveform or use the exact selection dialog.
2. Switch to STFT and Shift-drag a rectangle. You can also use the box selection button or enter lower and upper limits. Focus the frequency axis for a closer view.
3. Choose **Measure selection**. Read band energy share and band RMS. Moving only the frequency boundaries reuses the accumulated power spectrum.

Band share integrates the Welch power spectrum across the requested frequency interval. Loudness and clipping still use the full bandwidth of the chosen time range. Audio export trims by time. Frequency selection has no filtering effect on the rendered audio.

### Multiple ranges

Mark each range, then open **Analysis → Marked ranges** for separate measurements and a combined report. Point markers are for navigation. Use **Measurement snapshot** to compare a stored baseline with current readings.

## Quality metrics

**LUFS-I, LUFS-M, LUFS-S, LRA and True Peak** use libebur128. Momentary and short-term windows span about 400 ms and 3 s. Very short or quiet material can lack a valid reading. True Peak in dBTP includes estimated intersample peaks.

**RMS Percentile Range** is P95 minus P10 of the 100 ms RMS blocks above the silence threshold, in dB. The noise floor estimate uses P05 of the same distribution. LRA uses the gated short-term loudness distribution in EBU Tech 3342 and is expressed in LU.

**Crest Factor** is the dB difference between sample peak and overall RMS. **PLR** subtracts integrated loudness from True Peak for the entire range. **PSR** subtracts short-term loudness from True Peak within the same rolling three seconds, every 100 ms. Quality shows the lowest valid PSR and its time. The offline chart shows the series.

**DR Meter · Auralis 3 s v1** operates on complete, non-overlapping three-second blocks per channel. Average the mean square of the loudest 20 percent of blocks, rounding the count up. Multiply the mean by two and take its square root for a sine-calibrated RMS. Take the dB ratio of the second highest block sample peak to this RMS, then average valid channel readings in dB. At least two blocks with signal are required. Other DR meters can use different rules.

Open **Help → Accuracy results** to inspect and copy the recorded results. Choose **Full report** to see the signed error distributions and tolerances in your browser. Expand cases or export the filtered data as CSV. The report works offline.

**Full scale and silence** count full-scale samples across measured channels. Consecutive events and True Peak help locate potential overloads. Silence events require at least 200 ms of continuous low-level audio. The threshold affects silence and RMS Percentile Range.

**Bandwidth and provenance** include a quantization estimate on a 24-bit grid. Dither, floating-point processing and lossy coding can affect it. Instrumentation, microphone response or deliberate mastering can all produce sharp high-frequency cutoffs. Treat transcode, upsampling and compression warnings as clues.

**Music features** include tempo, key, chords, pitch and structure estimated by signal processing. Dense mixes or percussion can give ambiguous results. Duplicate candidates use title and duration. Library similarity uses MFCC and other descriptors. Press Ctrl+K for a separate CLAP or MERT search.

## Alignment, null and ABX

Assign seekable recordings to A and B from files or the queue. Place the reference anchor near a shared transient. Automatic alignment uses cross-correlation within up to three seconds either way. Try a manual B offset for different introductions or weak matches. Positive offset reads later samples from B.

Loudness matching attenuates the louder source. It uses indexed full-track LUFS when available for both tracks, otherwise a reference excerpt. The comparison runs on the overlapping interval at a common rate capped at 192 kHz.

A, B, X and difference monitoring share a timeline. Listening switches use a short 5 ms transition. The numerical null uses aligned, level-adjusted A minus B. Fractional delay, clock drift, phase and resampling can all contribute to a residual.

In each blind round X is randomly assigned to A or B and plots are hidden. Listen as needed before answering. The one-sided binomial probability gives the chance of at least this many correct answers under fair guessing. Decide on the trial count in advance and keep all submitted rounds.

## DSP and plug-ins

The chain starts bypassed. Use **Ctrl+B** to toggle global bypass. Select a module, adjust it and enable it. Drag to reorder. Allow preamp headroom for EQ boosts. Use the post-DSP and pre-output taps to inspect results.

The rack includes 10, 15 and 31-band graphic EQ, parametric EQ, IIR and FIR filters, partitioned convolution, gate, compressor, expander, stereo matrix, crossfeed, delay, polarity and limiting. The convolution processor accepts up to 65,536 taps.

### VST3 and CLAP

Press **Alt+7**, choose the plug-in module and load a trusted x64 effect or scan a folder. A scan inspects up to 256 modules. Chain up to eight VST3 or CLAP effects in any order. Select a slot to bypass, move, remove or reload it. Enable the module and turn off global bypass.

Each slot runs in its own process with your user permissions. Failures bypass the affected slot. Reload it after addressing the cause. Review plug-in paths and authorize the plug-ins again when reopening projects. The stopped preview skips external effects. Play audio and select the post-DSP tap to inspect their output.

The generic controls cover up to 512 parameters. Choose **Capture plugin state** to read the internal state of a compatible plug-in, up to 2 MiB per slot. Automation interpolates linearly between source timeline points. Each effect accepts up to 32 lanes and 256 points per lane. Each processing step spans at most 256 frames.

Delay compensation uses the latency reported by each effect. A Float32 main bus can have up to eight channels. Stereo effects process the front pair and delay the remaining channels to match. Rendering trims the accumulated delay at the start and flushes the tail. Native editors, MIDI instruments and multiple buses are outside this host's scope.

## Inputs and streams

Open **Tools → Inputs & loopback** to analyze a microphone, line input, ASIO input or WASAPI system loopback. Capture feeds the analysis path without sending the signal back to the speakers. Check Windows microphone permissions if necessary.

### Receive external audio

Press **Ctrl+U** for network audio. Automatic detection suits HTTP(S) and radio. To receive raw PCM from SDRX or a similar sender, match its protocol, sample rate and channel count. Raw PCM uses signed 16-bit little-endian samples. An example listener address is `udp://0.0.0.0:7355`.

RTP L16 uses network byte order. Choose mono or stereo with a listener such as `rtp://0.0.0.0:5004`. Static payloads 10 and 11 and dynamic payloads 96 through 127 are supported. The display tracks received, missing, late and malformed packets and jitter. Gaps are filled with silence.

More prebuffering absorbs extra jitter at the cost of startup delay. The local queue time excludes upstream latency. Stream addresses may appear in local sessions and projects. Omit credentials.

## Signals and measurement

Use a generated reference or a local recording. Lower volume before playing a tone, impulse or sweep. A generator measurement describes the digital signal. Measuring hardware or a room requires a recording of its actual response.

### Distortion

Enter the known fundamental. The meter fits sine and cosine components at the requested frequency and checks harmonics up to order 12 or Nyquist. THD+N includes residual energy after removing the fundamental and DC. SINAD expresses the inverse relationship. Two-tone IMD checks sum, difference and selected third-order products. Musical harmonics confound these methods.

### Impulse and transfer

Impulse mode shows arrival time, energy decay and ETC. Limited decay range prevents a reliable RT60 extrapolation. In two-channel transfer mode use left as reference and right as response to inspect magnitude, phase, group delay and correlation lag. SPL conversion requires a known reference and fixed gain. Recalibrate after changing microphone or preamp settings.

## Reports and rendering

The Analysis menu exports track reports, spectra and live snapshots. Selections and marked ranges have separate reports. Use HTML or PDF for reading, CSV or JSON for calculations and SVG for vector spectra. Batch analysis processes the queue or the filtered library.

**Ctrl+S** saves an .auralis project with media references, queues, markers, parameters, layouts and available measurement snapshots. Keep the original media. Unavailable paths are skipped when moving between computers. Local devices, monitor volume and language stay under your control.

**Ctrl+E** renders a track or selection to stereo WAV, FLAC, ALAC, AAC, MP3, Opus or Ogg Vorbis. Speed and pitch apply. DSP is optional. Monitor volume and playback normalization are excluded. Basic tags are copied except for WAV. Try lossless output first to evaluate processing.

The cache, log and library live under the local application data directory. Clearing cached results keeps media, queues and the library index. Press F5 if another program modified a source while retaining its size and modification time.

## Keyboard shortcuts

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

Press **Ctrl+K** or right-click a local track in the library. The models in the models directory run on this computer. Automatic mode selects DirectML or CPU per task. Some accelerated models can fall back to the CPU. You can pause or cancel a job. An active inference block may take a moment to finish.

### Text, similarity and labels

Describe a sound in English or Chinese and press Enter. The first search builds CLAP features for available local tracks. Choose **Update index** to process missing tracks in advance or **Indexed only** to skip them. Double-click a result to play. Row actions include queueing, similarity search and separation.

Similar music supports independent CLAP and MERT indexes. Clearing one index keeps your files, library and measurement reports. Scores are cosine similarities, can be negative and are best compared within one search. Labels are ranked from a fixed vocabulary. Click a label to put its description into the search box. The app leaves file tags untouched.

### Stem separation

Use HTDemucs for vocals and accompaniment, or drums, bass, other and vocals. BS-RoFormer uses CPU for two stems and requires 8 GiB of free memory. Choose the full track or a time selection from Offline analysis, browse to a destination and choose **Separate**. Audition the stems or append them to the queue. Output goes into a new subfolder as stereo 44.1 kHz 32-bit floating-point WAV.

### Notes, pitch and transcription

**Basic Pitch** offers a note threshold and minimum duration. MIDI places the start of the chosen range at zero and uses a fixed 120 BPM clock to preserve physical time. CSV includes both source and selection-relative times.

**RMVPE** estimates vocal pitch every 10 ms. Scroll to zoom and move the pointer to inspect pitch and salience. CSV indicates voiced frames. Instruments in a dense mix can influence the estimate.

**Whisper** supports automatic or manual language selection. Correct each line and its timing, then export LRC, SRT, VTT or TXT. Confirm to use the draft as lyrics and replace the manual binding for the source track. For songs, try separating vocals first. Singing, noise and silence can cause errors or omissions.

HTDemucs and MERT weights are licensed under CC BY-NC 4.0 for noncommercial use only. Check your rights to use both the source and any output.

## DSD and SACD

Open DSF, DSDIFF and readable, unencrypted SACD ISO files with **Open audio**. Tracks in stereo and multichannel areas appear separately. DSD64, 128, 256 and 512 are supported. Some DST segmentation layouts may be incompatible.

### Convert to PCM

Use the default PCM path for ordinary audio devices. In **Settings → DSD / SACD** choose 88.2, 176.4 or 352.8 kHz and a low-pass cutoff of 30, 40, 50 or 70 kHz. The effective cutoff is capped at 38 percent of the conversion rate. Gain ranges from −6 to +6 dB. Offline analysis, comparisons and rendering use PCM.

### Passthrough to a compatible DAC

**Lower the hardware volume first.** An incompatible device can emit loud noise. Check the DAC and driver documentation for mode, connection, rate and channel support.

1. In Audio output select a specific device. DoP requires two-channel WASAPI exclusive output with a 24-bit or 32-bit integer container at the DSD bit rate divided by 16. Native DSD requires an ASIO driver that can negotiate DSD mode.
2. Confirm support and enable the matching mode in DSD / SACD. This choice lasts for the current session only. Unsupported rates or devices stop playback.
3. Passthrough bypasses software gain, speed adjustments, DSP and live meters. Mute remains available. Adjust volume on the DAC and check its mode display. Choose **Convert to PCM** to restore normal processing.
