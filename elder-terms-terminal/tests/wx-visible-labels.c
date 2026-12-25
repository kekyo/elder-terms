// Read the labels exposed by windows on a private test accessibility bus.
#include <atspi/atspi.h>
#include <stdio.h>
#include <string.h>

static void print_labels(AtspiAccessible *node, const char *request) {
  if (!node) return;
  char *name = atspi_accessible_get_name(node, NULL);
  if (name && *name) {
    if (strcmp(request, "positions\n") == 0) {
      AtspiStateSet *states = atspi_accessible_get_state_set(node);
      if (atspi_state_set_contains(states, ATSPI_STATE_SHOWING) &&
          atspi_state_set_contains(states, ATSPI_STATE_VISIBLE)) {
        AtspiComponent *component = atspi_accessible_get_component_iface(node);
        if (component) {
          AtspiRect *rect = atspi_component_get_extents(component, ATSPI_COORD_TYPE_SCREEN, NULL);
          if (rect) printf("%d %d ", rect->x + rect->width / 2, rect->y + rect->height / 2);
          g_free(rect);
          g_object_unref(component);
        }
      }
      g_object_unref(states);
    } else if (strcmp(request, "sensitivity\n") == 0) {
      AtspiStateSet *states = atspi_accessible_get_state_set(node);
      printf("%s\t", atspi_state_set_contains(states, ATSPI_STATE_SENSITIVE) ? "enabled" : "disabled");
      g_object_unref(states);
    }
    puts(name);
  }
  g_free(name);
  int count = atspi_accessible_get_child_count(node, NULL);
  for (int i = 0; i < count; ++i)
    print_labels(atspi_accessible_get_child_at_index(node, i, NULL), request);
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
      print_labels(desktop, request);
      puts("END");
      fflush(stdout);
    }
  } else print_labels(atspi_get_desktop(0), "");
  atspi_exit();
  return 0;
}
