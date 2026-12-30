#include <efi.h>
#include <elf.h>
#include "bootinfo.h"

static struct boot_info boot;

static EFI_STATUS open_kernel(EFI_HANDLE image, EFI_BOOT_SERVICES *bs,
                              EFI_FILE_HANDLE *file)
{
    EFI_GUID loaded_guid = EFI_LOADED_IMAGE_PROTOCOL_GUID;
    EFI_GUID fs_guid = EFI_SIMPLE_FILE_SYSTEM_PROTOCOL_GUID;
    EFI_LOADED_IMAGE *loaded;
    EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *fs;
    EFI_FILE_HANDLE root;
    EFI_STATUS status = bs->HandleProtocol(image, &loaded_guid, (void **)&loaded);
    if (EFI_ERROR(status))
        return status;
    status = bs->HandleProtocol(loaded->DeviceHandle, &fs_guid, (void **)&fs);
    if (EFI_ERROR(status))
        return status;
    status = fs->OpenVolume(fs, &root);
    if (EFI_ERROR(status))
        return status;
    status = root->Open(root, file, L"\\kernel.elf", EFI_FILE_MODE_READ, 0);
    root->Close(root);
    return status;
}

static EFI_STATUS read_at(EFI_FILE_HANDLE file, UINT64 offset, void *dest, UINTN size)
{
    EFI_STATUS status = file->SetPosition(file, offset);
    if (EFI_ERROR(status))
        return status;
    UINTN count = size;
    status = file->Read(file, &count, dest);
    if (EFI_ERROR(status))
        return status;
    return count == size ? EFI_SUCCESS : EFI_LOAD_ERROR;
}

typedef void (*kernel_entry)(const struct boot_info *);

static EFI_STATUS load_kernel(EFI_FILE_HANDLE file, EFI_BOOT_SERVICES *bs,
                              kernel_entry *entry)
{
    // UEFI uses the maximum position to seek to the end of a file.
    UINT64 file_size;
    EFI_STATUS status = file->SetPosition(file, UINT64_MAX);
    if (EFI_ERROR(status))
        return status;
    status = file->GetPosition(file, &file_size);
    if (EFI_ERROR(status))
        return status;

    Elf64_Ehdr header;
    status = read_at(file, 0, &header, sizeof(header));
    if (EFI_ERROR(status))
        return status;
    const unsigned char *id = header.e_ident;
    if (id[0] != ELFMAG0 || id[1] != ELFMAG1 || id[2] != ELFMAG2 ||
        id[3] != ELFMAG3 || id[EI_CLASS] != ELFCLASS64 ||
        id[EI_DATA] != ELFDATA2LSB || header.e_type != ET_EXEC ||
        header.e_machine != EM_X86_64 || header.e_phentsize != sizeof(Elf64_Phdr))
        return EFI_LOAD_ERROR;

    UINT64 table_size = header.e_phnum * sizeof(Elf64_Phdr);
    if (header.e_phoff > file_size || table_size > file_size - header.e_phoff)
        return EFI_LOAD_ERROR;

    // Panix uses page-aligned, identity-mapped segments in address order.
    UINT64 next = EFI_PAGE_SIZE;
    for (UINTN i = 0; i < header.e_phnum; ++i) {
        Elf64_Phdr p;
        status = read_at(file, header.e_phoff + i * sizeof(p), &p, sizeof(p));
        if (EFI_ERROR(status))
            return status;
        if (p.p_type != PT_LOAD)
            continue;
        if (p.p_paddr != p.p_vaddr || p.p_paddr < next ||
            p.p_paddr % EFI_PAGE_SIZE || p.p_filesz > p.p_memsz ||
            p.p_memsz > UINT64_MAX - p.p_paddr ||
            p.p_offset > file_size || p.p_filesz > file_size - p.p_offset)
            return EFI_LOAD_ERROR;
        if (!p.p_memsz)
            continue;
        next = p.p_paddr + p.p_memsz;
        EFI_PHYSICAL_ADDRESS address = p.p_paddr;
        status = bs->AllocatePages(AllocateAddress,
            (p.p_flags & PF_X) ? EfiLoaderCode : EfiLoaderData,
            EFI_SIZE_TO_PAGES(p.p_memsz), &address);
        if (EFI_ERROR(status))
            return status;
        if (p.p_filesz) {
            status = read_at(file, p.p_offset, (void *)address, p.p_filesz);
            if (EFI_ERROR(status))
                return status;
        }
        bs->SetMem((void *)(address + p.p_filesz), p.p_memsz - p.p_filesz, 0);
        if ((p.p_flags & PF_X) && header.e_entry >= address &&
            header.e_entry < address + p.p_filesz)
            *entry = (kernel_entry)header.e_entry;
    }
    return *entry ? EFI_SUCCESS : EFI_LOAD_ERROR;
}

static struct framebuffer get_framebuffer(EFI_BOOT_SERVICES *bs)
{
    EFI_GUID guid = EFI_GRAPHICS_OUTPUT_PROTOCOL_GUID;
    EFI_GRAPHICS_OUTPUT_PROTOCOL *gop;
    if (EFI_ERROR(bs->LocateProtocol(&guid, NULL, (void **)&gop)) ||
        !gop->Mode || !gop->Mode->Info)
        return (struct framebuffer){0};

    EFI_GRAPHICS_OUTPUT_PROTOCOL_MODE *mode = gop->Mode;
    EFI_GRAPHICS_OUTPUT_MODE_INFORMATION *info = mode->Info;
    enum pixel_format format;
    switch (info->PixelFormat) {
    case PixelRedGreenBlueReserved8BitPerColor:
        format = PIXEL_RGBX;
        break;
    case PixelBlueGreenRedReserved8BitPerColor:
        format = PIXEL_BGRX;
        break;
    default:
        return (struct framebuffer){0};
    }

    if (!mode->FrameBufferBase || !info->HorizontalResolution ||
        !info->VerticalResolution || info->PixelsPerScanLine < info->HorizontalResolution ||
        (uint64_t)info->PixelsPerScanLine * info->VerticalResolution > mode->FrameBufferSize / 4)
        return (struct framebuffer){0};

    return (struct framebuffer){
        .base_address = mode->FrameBufferBase,
        .size = mode->FrameBufferSize,
        .width = info->HorizontalResolution,
        .height = info->VerticalResolution,
        .pixels_per_scanline = info->PixelsPerScanLine,
        .pixel_format = format,
    };
}

static EFI_STATUS start_kernel(EFI_HANDLE image, EFI_BOOT_SERVICES *bs,
                               kernel_entry entry)
{
    boot.framebuffer = get_framebuffer(bs);
    UINTN size = 0, key, stride;
    UINT32 version;
    EFI_MEMORY_DESCRIPTOR *map = NULL;
    EFI_STATUS status = bs->GetMemoryMap(&size, map, &key, &stride, &version);
    if (status != EFI_BUFFER_TOO_SMALL)
        return EFI_LOAD_ERROR;

    // Leave room for allocations that change the map itself.
    UINTN capacity = size + 8 * stride;
    status = bs->AllocatePool(EfiLoaderData, capacity, (void **)&map);
    if (EFI_ERROR(status))
        return status;
    for (;;) {
        size = capacity;
        status = bs->GetMemoryMap(&size, map, &key, &stride, &version);
        if (EFI_ERROR(status))
            return status;
        boot.memory_map = map;
        boot.map_size = size;
        boot.descriptor_size = stride;
        boot.descriptor_version = version;
        status = bs->ExitBootServices(image, key);
        if (status != EFI_INVALID_PARAMETER)
            break;
        // The map changed. Refresh the key without intervening firmware calls.
    }
    if (EFI_ERROR(status))
        return status;
    entry(&boot);
    __builtin_unreachable();
}

EFI_STATUS efi_main(EFI_HANDLE image, EFI_SYSTEM_TABLE *system)
{
    EFI_BOOT_SERVICES *bs = system->BootServices;
    EFI_FILE_HANDLE file;
    kernel_entry entry = NULL;
    CHAR16 *error = L"Panix: cannot open kernel.elf\r\n";
    EFI_STATUS status = open_kernel(image, bs, &file);
    if (!EFI_ERROR(status)) {
        error = L"Panix: cannot load kernel.elf\r\n";
        status = load_kernel(file, bs, &entry);
        file->Close(file);
        if (!EFI_ERROR(status)) {
            error = L"Panix: firmware handoff failed\r\n";
            status = start_kernel(image, bs, entry);
        }
    }
    system->ConOut->OutputString(system->ConOut, error);
    return status;
}
