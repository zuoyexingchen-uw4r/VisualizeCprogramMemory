/*6、	熟悉字符串常用库函数的功能，并用实例解读库函数使用注意的问题*/

#include<stdio.h>
#include<stdlib.h>
#include<string.h>
#include<math.h>


int main(){
	char list[]={"abcdefg"};
	char list2[20];
	char list3[]={"ABCDEFG"};
	char *ptr;
	
	
	strcpy(list2,list);
	
	printf("list2:%s  list%s\n",list2,list);
	
	printf("strcmp %d\n",strcmp(list,list3));
	
	printf("strlen %d sizeof/sizeof %llu\n",strlen(list),(long long unsigned int)(sizeof(list)/sizeof(char)));
	
	printf("strcat result %s\n",strcat(list2,list));
	
	printf("search for <str> in list,input str:");
	gets(list2);
	printf("\n");
	ptr=strstr(list,list2);
	if(ptr==NULL){
		printf("未找到字符串！");
	}else{
		printf("在list的第%llu位发现匹配的字符串",(long long unsigned int)(abs((ptr-list))/sizeof(char))+1);
	}
	
	
	
	return 0;
}
