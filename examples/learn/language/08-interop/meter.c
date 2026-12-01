static int meter_value = 42;

void *xl_lesson_meter(void)
{
    return &meter_value;
}

int xl_lesson_read_meter(void *handle)
{
    return *(const int *)handle;
}
