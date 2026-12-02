# License compatibility rationale for S1d and P1 — 2026-12-02

Status: **owner-confirmed S1d clarification**, 2026-12-02.
[S1d](2026-09-27-plan-review-and-decisions.md#finding-s1--exiftool-is-not-architecturally-symmetric-with-exiv2)
selects Apache-2.0 for libumm's own source.
[P1/P2](2026-09-29-stage-10-review-release-and-licensing.md#42-the-exiv2-gpl-analysis--correcting-one-assumption)
already establish GPL-3.0 distribution of binaries containing Exiv2, whether
statically or dynamically linked. This document explains that compatibility
basis, the GPLv3/AGPLv3 bridge, and the limits of process separation.

This is the project's compliance rationale, not legal advice or a guarantee
about every integration. Whether components form a single copyright work is
fact- and jurisdiction-dependent; obtain qualified legal advice where needed.

## Apache-2.0 and GPL versions

Apache-2.0 is compatible with GPLv3, but not GPLv2-only. Both the
[FSF license list](https://www.gnu.org/licenses/license-list.html#apache2) and
the [Apache Software Foundation's compatibility explanation](https://www.apache.org/licenses/GPL-compatibility.html)
identify Apache's patent-termination and indemnification provisions as
obstacles under GPLv2.

Relevant provisions are Apache-2.0 section 3 (patent grant and termination)
and section 9 (accepting warranty or additional liability), in
[`LICENSE`](../../LICENSE). GPLv3 provides an explicit patent framework in
section 11 and permits specified additional terms in section 7, including
indemnification in **7(f)**. Section 7(b) concerns notices/attributions;
7(e) concerns trademarks, not indemnification. GPLv3 section 10 also
prohibits initiating specified patent-infringement litigation. These are not
identical clauses copied from Apache; the compatibility conclusion concerns
the licenses as a whole.

Compatibility is **one-way**: Apache-2.0 code may be included in a combined
work conveyed under GPLv3 while preserving applicable Apache license,
copyright, attribution, modification and NOTICE requirements. That does not
permit GPLv3 code or the combined work to be distributed under Apache-only
terms, and does not remove Apache-2.0 from libumm's own source.

Exiv2 is **GPL-2.0-or-later**, not GPL-2.0-only. The later-version option
allows use under GPLv3 for the combination with Apache-2.0 libumm. It does
not make Apache-2.0 compatible with GPLv2 itself. This is the existing P1
basis for libumm's full binary releases, not a new exception to Exiv2's
license.

## GPLv3 and AGPLv3

[GPLv3 section 13](https://www.gnu.org/licenses/gpl-3.0.html#section13) and
[AGPLv3 section 13](https://www.gnu.org/licenses/agpl-3.0.html#section13)
expressly permit linking or combining works under those licenses into a
single work. Each part retains its respective license terms; this is a
specific permission, not blanket permission to relicense AGPL code as GPL.
GPLv2-only has no equivalent bridge.

The AGPL network-interaction requirements apply to the **combination as
such**, not just an isolated AGPL file or library. AGPLv3 section 13 requires
a modified version supporting remote interaction to prominently offer its
Corresponding Source to users interacting with it over a network. That
source includes incorporated GPLv3 work under the section 13 permission.
This is not a requirement to publish all unrelated software on the same
server, nor does ordinary GPLv3 alone impose an AGPL-style source offer
merely because software is used over a network.

No AGPL component is identified in the existing P1 dependency inventory.
This explains a possible consumer integration; it neither introduces an
AGPL dependency nor changes libumm's license. A consumer combining an
AGPLv3 application with the Exiv2-containing libumm build must consider
the GPLv3/AGPLv3 bridge and its network-source obligations.

## Linking and process boundaries

The [FSF FAQ on GPL libraries](https://www.gnu.org/licenses/gpl-faq.html#IfLibraryIsGPL)
treats both static and dynamic linking as combinations requiring compatible
licenses. libumm follows that conservative compliance position for Exiv2:
switching to `.so`, `.dll` or `.dylib` does not provide an Apache-only
distribution route. P2's shared-library option is for packaging and
substitutability, not avoiding copyleft.

Separate processes using CLI arguments, pipes or sockets normally indicate
separate programs, but **IPC or HTTP is not an automatic legal safe harbor**.
The [FSF FAQ on aggregation](https://www.gnu.org/licenses/gpl-faq.html#MereAggregation)
also considers the semantics of communication: intimate exchange of internal
data structures can indicate a combined program despite a process boundary.
Mere aggregation and private use should not be confused with conveying a
combined work.

For libumm, S1a/S1c retain the existing ExifTool model: invoke an independently
installed program out-of-process and never bundle it. This rationale does
not authorize a new bundling model. An independently operated AGPL service
can have its own network-source obligations without automatically imposing
them on every independent client.

| Combination in a single conveyed work | Compatibility basis |
|---|---|
| Apache-2.0 + GPL-2.0-only | Incompatible absent separate permission or an applicable exception. |
| Apache-2.0 + GPLv3 | Compatible; convey the combination under GPLv3 and retain applicable Apache notices and terms. |
| Apache-2.0 + GPL-2.0-or-later | Use the GPLv3 option for the combination, as with Exiv2. |
| GPLv3 + AGPLv3 | Section 13 permission; respective terms remain and AGPL network requirements apply to the combination as such. |
| GPL-2.0-only + AGPLv3 | No section 13 compatibility bridge; separate permission or an applicable exception is needed. |
| Independent programs communicating over CLI/IPC/HTTP | Assess independence and each program's obligations; the transport alone does not settle compatibility. |

This table assumes the stated licenses without additional permissions.
Likewise, "MIT/BSD" is not a universal compatibility category: the exact
license matters (for example, original advertising-clause BSD differs from
two- and three-clause BSD).

## S1d owner confirmation and release consequences

On 2026-12-02, the owner approved the recommendation to confirm Apache-2.0
for libumm's own source and retain GPL-3.0 for full binary distributions:
"I like your recommendation, please document this as the decision for S1d".
This resolves S1d's provisional status without changing P1/P2 or relicensing
any third-party component.

- libumm's own source is Apache-2.0 under S1d. The existing Apache-2.0
  `LICENSE` text remains unchanged; `NOTICE.md` records the confirmation.
- Full binaries containing Exiv2 are conveyed under GPL-3.0 under P1,
  regardless of static or shared linkage. Preserve the applicable notices
  and license texts, and provide Corresponding Source as specified by P1
  and the [release checklist](../release-checklist.md).
- S1d's owner-confirmation release gate is settled. Version, CI, artifact,
  publication and post-release verification gates remain independent and
  must still follow the checklist.

The license text, not this summary, controls. GPLv3 is also available
locally in [`licenses/GPL-3.0.txt`](../../licenses/GPL-3.0.txt).
