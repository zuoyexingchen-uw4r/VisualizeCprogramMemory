#include<stdio.h>

//int var_global;

int func(int a,int **ptr_b);


int main(){
	
	int * ptr; 
	int ** ptr_ex=&ptr;
	//printf("var_global %d\n",var_global);
	func(12,ptr_ex);
	printf("\n"); 
	//var_global=25;
	printf("outside the func and fetch the value of c:\nvalue:%d\naddr:%p\n",*ptr,ptr);//在函数外部读取函数内static变量的值 
	*ptr = 25; //写入新的值 
	
	func(12,ptr_ex);
	return 0;
} 

int func(int a,int **ptr_b){
	int b;
	static int c=5;
	register int d;
	printf("----------------------------------\n");
	printf("auto: %d\nstatic:%d\nregister:%d\n",b,c,d);
	//printf("var_global %d\n",var_global);
	
	b=a;
	c=a;
	d=a;
	
	*ptr_b=&c;
	
	printf("----------------------------------\n");
	printf("auto: %d\nstatic:%d\nregister:%d\n",b,c,d);
	printf("----------------------------------\n");
	return 0;
}
