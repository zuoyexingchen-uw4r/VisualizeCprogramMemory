#include<stdio.h>
#include<math.h>

double compute(int input);


int main() {
	int input = 0;
	scanf("%d", &input);

	printf("%d^1/2=%.5f", input, compute(input));

	return 0;

}

double compute(int input) {
	double sup, inf;

	inf = 0.0;
	sup = (input + 1) * (input + 1);

	for (; (sup - inf) > 1e-7;) {
		if (((inf + sup) / 2) * ((inf + sup) / 2) > input) {
			sup = (inf + sup) / 2;
		} else {
			inf = (inf + sup) / 2;
		}
	}
	return sup;
}
