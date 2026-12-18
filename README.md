# Signal Cult for VCV Rack 2

**[Open the manuals and downloads](https://rewired.github.io/signal-cult-vcv/)**

Signal Cult brings sequencing, sound design and video synthesis into VCV Rack. Use Audio and Video in one patch, or use Link to play in time with another Rack session. The current plugin builds are for Windows x64.

| Project | Try it | Download |
| --- | --- | --- |
| [Audio](https://github.com/rewired/signal-cult-audio-vcv) | Write a sequence in [Drift’s Melody Lab](https://rewired.github.io/signal-cult-audio-vcv/drift/#lab) or compare 71 filters in [Filter Cult’s Listening Lab](https://rewired.github.io/signal-cult-audio-vcv/filtercult/#lab). | [Audio releases](https://github.com/rewired/signal-cult-audio-vcv/releases/latest) |
| [Video](https://github.com/rewired/signal-cult-video-vcv) | [Animate a scene with drums](https://rewired.github.io/signal-cult-video-vcv/#drum-visuals) or explore the fractal corridor in [The Architecture of Silence](https://rewired.github.io/signal-cult-video-vcv/#labyrinth). | [Video releases](https://github.com/rewired/signal-cult-video-vcv/releases/latest) |
| [Link](https://github.com/rewired/signal-cult-link-vcv) | [Connect two Rack sessions](https://rewired.github.io/signal-cult-vcv/link/#start) to share tempo, transport and control signals. Use a trusted, isolated local network. | [Link preview](https://github.com/rewired/signal-cult-link-vcv/releases/tag/v0.0.0) |

## About this repository

This repository hosts the landing page and the [Link manual](https://rewired.github.io/signal-cult-vcv/link/). Audio and Video publish their manuals from their own repositories.

Open `index.html` in a browser to preview the site locally. GitHub Pages serves the root of `main` directly. No build step is required.

To refresh the Link manual, run `python docs/build.py` in the Link repository and copy the generated `Signal Cult Link.html` to `link/index.html` here. Check the preview download links in both this README and the landing page when the version changes.

The site uses Oxanium SemiBold under the [SIL Open Font License](assets/Oxanium-OFL.txt).
