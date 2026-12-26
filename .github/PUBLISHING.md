# Publishing Waterline

## Source and browser demo

1. Review `git status --short`, the staged diff, untracked files and commit history before making the repository public. Include the new files needed by the code and tests. Keep `local/`, private builds, exports, device backups, credentials, SDKs and firmware images out of Git. Review GitHub issues, releases and Actions logs for private information.
2. From a clean checkout, run `python -m unittest`, `node test_ui.cjs`, `node test_session.cjs` and `node test_dial.cjs`. Run `python build_demo.py` without `--history`. Open the resulting `Waterline-demo.html`, try a simulated spa, and expand **Credits and MIT License**. The build replaces any previous file of the same name.
3. Push the reviewed source and [workflow](workflows/demo.yml) to `main`. The workflow skips private repositories. When ready to publish, change the repository visibility to public.
4. Under [Settings → Pages](https://github.com/BobPritchett/Waterline/settings/pages), choose **GitHub Actions** as the source. The repository root contains the live dashboard, so publishing the root as a static site would serve the wrong page.
5. Under [Actions → Publish knob demo](https://github.com/BobPritchett/Waterline/actions/workflows/demo.yml), select **Run workflow** on `main`. Future pushes to `main` rebuild the site automatically. The workflow uploads only a fresh synthetic demo as `index.html`.
6. Open the deployment URL signed out, verify the [README demo link](https://bobpritchett.github.io/Waterline/) and [video](https://youtu.be/cwrHpvNtZOs), and check that the simulator works with no live controls or server. If GitHub reports a different Pages URL, update the README links.

## Firmware

The Pages workflow publishes no firmware. Before distributing a binary or a preloaded device, follow the [firmware licensing checklist](../THIRD_PARTY_NOTICES.md#before-distributing-a-binary-or-a-preloaded-knob). [Settings → About](../ELECROW.md#settings--about) shows credits and the location of the notices.

Build both PlatformIO targets in a clean workspace. Check the resulting maps, dependency versions, license notices, public source paths and font inventory. Run `python firmware/tools/package_release.py --build <clean-firmware/.pio/build> --core <framework-arduinoespressif32> --out <new-directory>` from the reviewed commit. The packager includes only selected files, the firmware and library sources, and the four first-install components where applicable. Never upload a raw device dump, combined factory image, ELF, linker map or development directory.

Run `python firmware/test/test_install.py <new-directory>` to test the actual ZIPs on simulated flash. Verify both downloads, scan the extracted files for private markers and test the update on identified hardware. Upload only the two tested ZIPs and `SHA256SUMS.txt` to the release for that commit. Verify the public downloads again.
