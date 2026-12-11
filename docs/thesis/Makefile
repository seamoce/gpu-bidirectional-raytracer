# Build the thesis PDF.
#
#   make            -> build/thesis.pdf   (uses tectonic if present, else latexmk)
#   make clean      -> remove build artefacts
#   make watch      -> rebuild on every save (tectonic)
#   make overleaf   -> thesis-overleaf.zip, ready to upload

MAIN      := thesis
OUTDIR    := build
TEX       := $(MAIN).tex
SOURCES   := $(TEX) preamble.tex references.bib \
             $(wildcard chapters/*.tex) $(wildcard front/*.tex) \
             $(wildcard appendices/*.tex) $(wildcard figures/tikz/*.tex) \
             $(wildcard listings/*.txt) $(wildcard figures/renders/*)

TECTONIC  := $(shell command -v tectonic 2>/dev/null)
LATEXMK   := $(shell command -v latexmk 2>/dev/null)

.PHONY: all clean watch overleaf

all: $(OUTDIR)/$(MAIN).pdf $(MAIN).pdf

ifeq ($(TECTONIC),)
ifeq ($(LATEXMK),)
$(warning Neither tectonic nor latexmk found. Install one of them:)
$(warning   brew install tectonic        # or  tectonic https://tectonic.new)
$(warning   brew install --cask mactex   # provides latexmk / pdflatex)
endif
endif

$(OUTDIR)/$(MAIN).pdf: $(SOURCES)
	@mkdir -p $(OUTDIR)
ifneq ($(TECTONIC),)
	tectonic -X compile $(TEX) --outdir $(OUTDIR)
else
	latexmk -xelatex -interaction=nonstopmode -halt-on-error \
	        -output-directory=$(OUTDIR) $(TEX)
endif

# The committed artefact: the PDF next to the sources.
$(MAIN).pdf: $(OUTDIR)/$(MAIN).pdf
	cp $(OUTDIR)/$(MAIN).pdf $(MAIN).pdf

watch:
	@mkdir -p $(OUTDIR)
	tectonic -X watch $(TEX) --outdir $(OUTDIR)

overleaf: $(OUTDIR)/$(MAIN).pdf
	rm -f $(OUTDIR)/$(MAIN)-overleaf.zip
	zip -r $(OUTDIR)/$(MAIN)-overleaf.zip $(TEX) preamble.tex references.bib \
	    chapters front appendices benchmarks figures listings -x "*.DS_Store"
	@echo "Wrote $(OUTDIR)/$(MAIN)-overleaf.zip"

clean:
	rm -rf $(OUTDIR)
