// Read the labels exposed by windows on a private test accessibility bus.
#include <atspi/atspi.h>
#include <stdio.h>
#include <string.h>

static void print_labels(AtspiAccessible *node, gboolean sensitivity) {
  if (!node) return;
  char *name = atspi_accessible_get_name(node, NULL);
  if (name && *name) {
    if (sensitivity) {
      AtspiStateSet *states = atspi_accessible_get_state_set(node);
      printf("%s\t", atspi_state_set_contains(states, ATSPI_STATE_SENSITIVE) ? "enabled" : "disabled");
      g_object_unref(states);
    }
    puts(name);
  }
  g_free(name);
  int count = atspi_accessible_get_child_count(node, NULL);
  for (int i = 0; i < count; ++i)
    print_labels(atspi_accessible_get_child_at_index(node, i, NULL), sensitivity);
  g_object_unref(node);
}

int main(int argc, char **argv) {
  if (atspi_init()) return 1;
  if (argc == 2 && strcmp(argv[1], "--observe") == 0) {
    // Use one accessibility client throughout the session. A fresh client
    // on every popup also enumerates defunct GTK menu objects.
    char request[32];
    while (fgets(request, sizeof(request), stdin)) {
      AtspiAccessible *desktop = atspi_get_desktop(0);
      atspi_accessible_clear_cache(desktop);
      print_labels(desktop, strcmp(request, "sensitivity\n") == 0);
      puts("END");
      fflush(stdout);
    }
  } else print_labels(atspi_get_desktop(0), FALSE);
  atspi_exit();
  return 0;
}
