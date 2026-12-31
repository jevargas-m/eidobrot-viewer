# Security

The viewer opens files that come from other people, so a recipe or PNG that crashes it, reads outside its memory or writes where it should not
is a security problem and we want to know. A recipe is only data: nothing in it is executed.

**Please do not open a public issue with the details.** Use
[*Report a vulnerability*](https://github.com/jevargas-m/eidobrot-viewer/security/advisories/new) in the Security tab. If that is not available,
open an issue that only asks for a private contact.

Include the file that causes it, the version (`viewer-min --version`) and your system. Only the latest version receives fixes.
