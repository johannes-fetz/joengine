Jo Engine theme for Doxygen (same colors and fonts as https://www.jo-engine.org/)

- jo-theme.css   colors and fonts (overrides doxygen's CSS variables)
- jo-header.html site bar (logo, version, links to jo-engine.org, Samples, GitHub)
- jo-footer.html footer with links
- *.woff2        Chakra Petch, Atkinson Hyperlegible, JetBrains Mono (SIL Open Font License)
- logo-compact.svg, favicon.svg

Settings in ../Doxyfile: HTML_HEADER, HTML_FOOTER, HTML_EXTRA_STYLESHEET, HTML_EXTRA_FILES,
PROJECT_ICON, HTML_COLORSTYLE = AUTO_DARK (keep an AUTO_* value: only these styles use the
CSS variables that jo-theme.css overrides).

jo-header.html and jo-footer.html come from "doxygen -w html" of doxygen 1.18.0. After a major
doxygen update, if the pages look broken, regenerate them with
    doxygen -w html new-header.html new-footer.html new.css Doxyfile
and copy the jo-bar / jo-footer blocks into the new files.
