// Installed by an administrator. Never pass caller arguments or environment
// to the privileged reader. The Studio closes stdin to end each recording.
#include <unistd.h>

int main(int argc, char **argv) {
  (void)argv;
  if (argc != 1 || geteuid() != 0 || chdir("/") != 0)
    return 1;

  char *const env[] = {"PATH=/usr/bin:/usr/sbin", "LC_ALL=C", NULL};
  char *const args[] = {
      "/usr/bin/timeout", "-k", "1", "305", "/usr/bin/socat", "-t0.15",
      "STDIO",
      "EXEC:/usr/bin/setpriv --pdeathsig KILL /usr/bin/stdbuf -oL -eL "
      "/usr/bin/libinput debug-events --show-keycodes",
      NULL};
  execve(args[0], args, env);
  return 1;
}
