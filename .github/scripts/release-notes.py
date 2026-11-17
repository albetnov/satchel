#!/usr/bin/env python3
"""Write release notes for commits since the nearest preceding tag."""

import json
import os
import subprocess
import urllib.request


def git(*args):
    return subprocess.check_output(["git", *args], text=True).strip()


head = git("rev-parse", "HEAD")
previous = subprocess.run(
    ["git", "describe", "--tags", "--abbrev=0", f"{head}^"],
    capture_output=True,
    text=True,
    check=False,
)
revision = f"{previous.stdout.strip()}..{head}" if previous.returncode == 0 else head
commits = git("rev-list", revision).splitlines()
repository = os.environ["GITHUB_REPOSITORY"]
token = os.environ["GH_TOKEN"]
api_url = os.environ.get("GITHUB_API_URL", "https://api.github.com")

for commit in commits:
    request = urllib.request.Request(
        f"{api_url}/repos/{repository}/commits/{commit}",
        headers={"Authorization": f"Bearer {token}", "Accept": "application/vnd.github+json"},
    )
    with urllib.request.urlopen(request) as response:
        data = json.load(response)
    contributor = data.get("author")
    author = f"@{contributor['login']}" if contributor else data["commit"]["author"]["name"]
    subject = data["commit"]["message"].splitlines()[0]
    print(f"{commit[:7]}: {subject} ({author})  ")
