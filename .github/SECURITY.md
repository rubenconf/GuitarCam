# Security

Please do not open a public issue for a security problem. Report it in private with **Security > Report a vulnerability** on the
GitHub page of this repository, and say how to reproduce it. Only the newest version gets fixes.

What GuitarCam exposes, to help you look:

- **The phone camera** is the only part that uses the network. Its HTTPS server runs while the phone is the chosen camera, answers only
  to addresses of a local network, and only with a random key that is new every time. It receives video and never gives any back.
- **Its certificate** is made on the PC. The key that signed it is thrown away at once, so installing it on a phone does not let anyone
  sign for other sites. The server's own key stays in the settings folder of the user.
- **Plugins** run inside the app with the rights of the user. Scanning them in another process protects from crashes, not from malice:
  install only plugins you trust.
