#include <stdio.h>


int main()
{


   int a[2][3] = {{1, 2, 3}, {4, 5, 6} };


    int *p[2] ={ a[1],a[0]};     


    printf("%d-", p[0][0]);


    printf("%d-", *(*(p+1)));


    printf("%d", *(*p+1));     


    return 0;
 

}
