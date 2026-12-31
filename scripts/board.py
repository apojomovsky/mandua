#!/usr/bin/env python3
"""Puts each open ticket in its column of the board, from what GitHub knows about it.

Usage: board.py [--dry-run]

Nobody has to move anything by hand: labels, claims, milestones and pull requests decide. The board
needs a permission of its own: gh auth refresh -h github.com -s project
"""

import json
import subprocess
import sys

OWNER, NUMBER, REPOSITORY = "apojomovsky", 9, "apojomovsky/mandua"
PRIORITIES = {"priority:high": "P0", "priority:normal": "P1", "priority:low": "P2"}

QUERY = """
query($owner: String!, $number: Int!, $after: String) {
  user(login: $owner) { projectV2(number: $number) {
    id
    fields(first: 50) { nodes { ... on ProjectV2SingleSelectField { id name options { id name } } } }
    items(first: 100, after: $after) {
      pageInfo { hasNextPage endCursor }
      nodes {
        id
        status: fieldValueByName(name: "Status") { ... on ProjectV2ItemFieldSingleSelectValue { name } }
        priority: fieldValueByName(name: "Priority") {
          ... on ProjectV2ItemFieldSingleSelectValue { name }
        }
        content { ... on Issue {
          number state milestone { title } labels(first: 20) { nodes { name } }
          repository { nameWithOwner }
          issueDependenciesSummary { blockedBy }
          closedByPullRequestsReferences(first: 10) { nodes { state } }
        } }
      }
    }
  } }
}"""


def column(ticket):
    """The column of an open ticket."""
    if any(change["state"] == "OPEN" for change in ticket["pulls"]):
        return "In review"
    if "in-progress" in ticket["labels"]:
        return "In progress"
    if "needs-decision" in ticket["labels"]:
        return "To decide"
    if ticket["milestone"] and not ticket["blockers"]:
        return "Ready"
    return "Backlog"


def ask(query, **variables):
    body = json.dumps({"query": query, "variables": variables})
    done = subprocess.run(
        ["gh", "api", "graphql", "--input", "-"], input=body, capture_output=True, text=True
    )
    if done.returncode:
        sys.exit(f"The board could not be changed: {done.stderr.strip()}")
    return json.loads(done.stdout)["data"]


def read():
    """The board and its open tickets."""
    items, after = [], None
    while True:
        board = ask(QUERY, owner=OWNER, number=NUMBER, after=after)["user"]["projectV2"]
        items += board["items"]["nodes"]
        page = board["items"]["pageInfo"]
        if not page["hasNextPage"]:
            return board, items
        after = page["endCursor"]


def main():
    board, items = read()
    fields = {field["name"]: field for field in board["fields"]["nodes"] if field}
    changes = []
    for item in items:
        issue = item["content"]
        if not issue or issue.get("state") != "OPEN":
            continue
        if issue["repository"]["nameWithOwner"] != REPOSITORY:
            continue
        labels = {label["name"] for label in issue["labels"]["nodes"]}
        wanted = {
            "Status": column(
                {
                    "labels": labels,
                    "milestone": issue["milestone"],
                    "blockers": issue["issueDependenciesSummary"]["blockedBy"],
                    "pulls": issue["closedByPullRequestsReferences"]["nodes"],
                }
            ),
            "Priority": next((PRIORITIES[name] for name in PRIORITIES if name in labels), None),
        }
        for name, value in wanted.items():
            now = item[name.lower()]
            if value and value != (now and now["name"]):
                option = next(o["id"] for o in fields[name]["options"] if o["name"] == value)
                changes.append((item["id"], fields[name]["id"], option))
                print(f"#{issue['number']} {name}: {value}")
    if "--dry-run" in sys.argv[1:]:
        return
    for begin in range(0, len(changes), 20):
        ask(
            "mutation {"
            + " ".join(
                f"c{at}: updateProjectV2ItemFieldValue(input: {{projectId: {json.dumps(board['id'])}, "
                f"itemId: {json.dumps(item)}, fieldId: {json.dumps(field)}, "
                f"value: {{singleSelectOptionId: {json.dumps(option)}}}}}) {{ clientMutationId }}"
                for at, (item, field, option) in enumerate(changes[begin : begin + 20])
            )
            + "}"
        )


if __name__ == "__main__":
    main()
