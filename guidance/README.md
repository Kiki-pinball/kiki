# Table Guidance

Edit the Markdown and examples here for the website and both Gadget editions. Start with
[the contribution guide](CONTRIBUTING.md). The initial edition brings together
the Gadget VPX guides and examples and the website's port and upgrade instructions.
Source labels retain their original paths for attribution and relative links.
The file and exampleFile fields locate the maintained copies in this directory.

## Prepare an edition

After review, increment the documentation version in catalog.json and update
the date and summary. Never change a published edition in place. From the Kiki
repository with sibling checkouts, run

```sh
python -B guidance/publish.py --output ../kiki-website/content/table-guidance.json --output ../kiki-gadget/docs/vpx/guidance.snapshot.json
```

To compare both copies without overwriting either one, run

```sh
python -B guidance/publish.py --check --output ../kiki-website/content/table-guidance.json --output ../kiki-gadget/docs/vpx/guidance.snapshot.json
```

Use this comparison when preparing the same edition for both readers. Between
app releases the website may carry a newer edition than the embedded fallback.
The generator is deterministic and offline.
A contributor can use `--output` with any scratch JSON path instead. Run
`python -B -m unittest discover -s guidance` before submitting.

## Distribution

Publish the website JSON as `https://kiki-pinball.com/content/table-guidance.json`
alongside the assembled site. Serve UTF-8 JSON without redirects and allow revalidation.
Verify its SHA-256 against the prepared file. The website embeds the same data for
offline use. Full embeds a fallback at build time and caches newer valid editions.
Lite opens the website at [the start topic](https://kiki-pinball.com/#convert/startup).
Keep that route working when updating the site.
A correction or rollback uses a higher edition. No application release is needed.
The generator does not deploy, commit, or publish anything.
