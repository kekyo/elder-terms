// Read the labels exposed by windows on a private test accessibility bus.
#include <atspi/atspi.h>
#include <stdio.h>

static void print_labels(AtspiAccessible *node) {
  if (!node) return;
  char *name = atspi_accessible_get_name(node, NULL);
  if (name && *name) puts(name);
  g_free(name);
  int count = atspi_accessible_get_child_count(node, NULL);
  for (int i = 0; i < count; ++i)
    print_labels(atspi_accessible_get_child_at_index(node, i, NULL));
  g_object_unref(node);
}

int main(void) {
  if (atspi_init()) return 1;
  print_labels(atspi_get_desktop(0));
  atspi_exit();
  return 0;
}
