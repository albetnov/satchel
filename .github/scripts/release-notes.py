#!/usr/bin/env python3
"""Write release notes for commits since the nearest preceding tag.

Output shape:

    Changelog:
    abc1234: commit message (@contributor1, @contributor2)

Each commit's author and any co-authors are listed (deduplicated). A commit
whose GitHub author is unresolved falls back to the git author name.
"""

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

def api_get(path):
    request = urllib.request.Request(
        f"{api_url}/repos/{repository}/{path}",
        headers={"Authorization": f"Bearer {token}", "Accept": "application/vnd.github+json"},
    )
    with urllib.request.urlopen(request) as response:
        return json.load(response)


def login_or_name(user, fallback):
    login = user.get("login") if user else None
    return f"@{login}" if login else fallback


print("Changelog:")
for commit in commits:
    data = api_get(f"commits/{commit}")
    names = [login_or_name(data.get("author"), data["commit"]["author"]["name"])]
    for entry in data.get("co_authors") or []:
        names.append(login_or_name(entry, entry.get("name", "?")))
    # Deduplicate while keeping order (author first, then co-authors).
    seen = set()
    unique = []
    for name in names:
        if name not in seen:
            seen.add(name)
            unique.append(name)
    subject = data["commit"]["message"].splitlines()[0]
    print(f"{commit[:7]}: {subject} ({', '.join(unique)})  ")
