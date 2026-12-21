#!/usr/bin/env python3
"""Counts the web simulator's visits as the website's (site/README.md, "The
audience"): adds Umami's tracker, served by the site (../assets/umami.js), to
the published simulator's page, and lets that page send to Umami
(connect-src). Run on the site being published, after the simulator is copied
in; a pull request's preview (SITE_NOINDEX=1) is left without it, as its
pages are, and the tracker only counts on the site's own address. A page it
already went through is left as it is (main's simulator, when a build does not
make its own).

    python3 tools/simulator_audience.py <site-dir>/simulator
"""
import os
import sys
from pathlib import Path

from app_identity import ROOT, app_id

sys.path.insert(0, os.path.join(ROOT, "library", "boreale-site"))
import boreale_site as boreale  # noqa: E402


def main() -> None:
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    if os.environ.get("SITE_NOINDEX") == "1":
        print("simulator_audience: a preview, no tracker")
        return
    # The site as the app's tools/build_site.py names it: the app's id, at SITE_URL.
    site = boreale.Site(app_id("APP_ID"), os.environ.get("SITE_URL"))
    page = Path(sys.argv[1]) / "index.html"
    html = page.read_text(encoding="utf-8")
    csp = "connect-src 'self';"
    counted = f"connect-src 'self' {boreale.UMAMI_GATEWAY};"
    tag = f"  {site.audience('../')}\n</head>"
    # A build that does not make its own simulator publishes main's, which
    # went through this already: leave it as it is.
    if html.count(counted) == 1 and html.count("</head>") == 1:
        print(f"simulator_audience: {page} is already counted")
        return
    if html.count(csp) != 1 or html.count("</head>") != 1:
        sys.exit(f"simulator_audience: {page} has not the one connect-src and </head> expected")
    html = html.replace(csp, counted).replace("</head>", tag)
    page.write_text(html, encoding="utf-8")
    print(f"simulator_audience: {page}, counted on {site.host}")


if __name__ == "__main__":
    main()
