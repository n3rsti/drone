{
  pkgs,
  ...
}:

{
  packages = [
    pkgs.clang
    pkgs.sigrok-cli
  ];
}
