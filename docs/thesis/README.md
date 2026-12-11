# Thesis — *Bidirectional Path Tracing: A Global Illumination Method on the GPU*

English edition of my 2013 master's thesis (University of Naples "Federico II",
Computer Science), translated from the Italian, re-typeset in LaTeX, re-drawn in TikZ
and annotated with what happened to the code afterwards.

**Read it here:** [`thesis.pdf`](thesis.pdf) (72 pages, ~3.7 MB).

This is the document that describes the algorithm implemented in this repository. The
code lives in [`src/`](../../src); the mapping from the pseudocode of the thesis to the
current files is in Appendix A of the PDF and, in short:

| Thesis | Repository |
|--------|------------|
| Ray casting / ray tracing (Ch. 4) | `src/kernel/rt_geometry.h` |
| Path tracing (Ch. 4) | `src/kernel/rt_sampling.h`, `rt_scattering.h` |
| Bidirectional path tracing, VLPs (Ch. 4-5) | `src/kernel/rt_integrator.h` |
| OpenMP CPU version (Ch. 5) | `src/backends/cpu/` |
| CUDA version (Ch. 5) | `src/backends/cuda/` |
| --- (post-2013) | `src/backends/metal/` |

## Layout

```
thesis.tex              main document: class, packages, includes
preamble.tex            fonts, colours, theorem styles, listings style, cleveref
references.bib          34 original references + 5 added for the 2026 edition
chapters/               01-introduction ... 07-conclusions
front/                  title page, dedication, abstract + Riassunto, notation
appendices/             reproduction guide for the current code base
figures/tikz/           every diagram, one file per figure, shared styles.tex
figures/renders/        the original render screenshots (compressed)
listings/               pseudocode and code fragments, included with \lstinputlisting
build/                  LaTeX intermediates (ignored)
thesis.pdf              the built document (committed)
```

## Building

With [Tectonic](https://tectonic.new) (what this was built with):

```bash
brew install tectonic
make                      # -> build/thesis.pdf, copied to ./thesis.pdf
```

With TeX Live / MiKTeX:

```bash
latexmk -xelatex thesis.tex
```

On **Overleaf**: `make overleaf` produces `build/thesis-overleaf.zip`; upload it and
select the XeLaTeX compiler (`texgyrepagella` fonts are resolved by `fontspec`). A
pdfLaTeX path also exists in `preamble.tex` (`mathpazo`), so `latexmk -pdf` works as
well if the TeX Gyre OpenType fonts are unavailable.

## What changed with respect to the 2013 edition

- **Language.** Full translation into English; the abstract is bilingual (English +
  Italian *Riassunto*).
- **Notation.** The original wrote radiance as $L(x \rightarrow \Theta)$ with $\Theta$
  and $\Psi$ as direction vectors. It now uses the standard $\vect{\omega}_{\mathrm i}$
  / $\vect{\omega}_{\mathrm o}$ convention, with a mapping table in the *Notation* page.
- **Mathematics.** Typos in the original formulas were corrected (the visibility
  function, the emission-importance cases, the Monte Carlo expansion, the three
  $\langle C_{ij}\rangle$ terms of the bidirectional estimator), and the proofs are
  typeset as proofs.
- **Figures.** Every conceptual diagram was redrawn in TikZ with one shared style:
  blue for camera transport, amber for light transport, dashed grey for shadow rays.
  The old EPS files had broken bounding boxes and Italian or missing labels; the render
  screenshots were kept (compressed) and their baked-in Italian labels cropped off.
  The four hand-drawn pgfplots graphs were rebuilt as styled plots.
- **Structure.** Added: abstract, acknowledgements, notation table, contributions list,
  a taxonomy of the methods, a "what the four families say" summary, conclusions with a
  lessons-learned section, and Appendix A on reproducing the work with the current code.
- **Honesty about the data.** The measurements are labelled as historical: the hardware
  of Chapter 6 is retired and was not re-run. What is reproducible today is the
  behaviour of the estimator, which Appendix A explains how to obtain.

## Notes on the numbers

All figures reported in Chapter 6 are the original 2013 measurements: PSNR of 42 dB at
10 seconds rising to 77 dB at 10 minutes against a 15-minute reference; iteration counts
of 43 to 11 432 in three minutes depending on scene and GPU.
