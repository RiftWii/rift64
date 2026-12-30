# Rift64 problem reporting

| Component | Source and changes | License |
| --- | --- | --- |
| QR code generator, certificate list and report flow | [RiftWii at 76196d5](https://github.com/KakarottoCake/Riftwii/tree/76196d5dc8f3ccd93679275876f49520c44f42b4). The QR code include path is local to Rift64. The report collector, menu and transport use Rift64's own code. | GPL-3.0-or-later |
| BearSSL 0.6 by Thomas Pornin | The C sources and headers in [vendor-bearssl](vendor-bearssl) come from the same [RiftWii revision](https://github.com/KakarottoCake/Riftwii/tree/76196d5dc8f3ccd93679275876f49520c44f42b4/vendor-bearssl). The upstream [BearSSL 0.6 archive](https://bearssl.org/bearssl-0.6.tar.gz) has SHA-256 `6705bba1714961b41a728dfc5debbe348d2966c117649392f8c8139efc83ff14`. | [MIT](vendor-bearssl/LICENSE.txt) |

See [README.md](README.md#license-and-credits) and the individual source
headers for the emulator's earlier credits and licenses.
