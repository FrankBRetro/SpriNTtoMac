/* drivetest FROM TO: one update, and what it did. test/drivetest.sh calls it */
#include <stdio.h>
#include "../mac/drive.h"
int main(int n, char **a)
{
	DRIVE_NEWS w;
	int ok = n == 3 && drive_update(a[1], a[2], &w);

	printf("%d added %d replaced %d removed %d kept %d failed %d stamp %d\n", ok, w.added, w.replaced, w.removed, w.kept, w.failed, drive_stamp(a[2]) > 0);
	return !ok;
}
