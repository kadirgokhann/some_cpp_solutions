#include <cstddef>
#include <cstdint>
#include <new>
#include <type_traits>
#include <utility>
#include <stdexcept>
#include <iostream>

class FixedBlockPool
{
	struct FreeNode
	{
		FreeNode* next;
	};

	void* 		poolMemory = nullptr;
	std::size_t blockSizeBytes = 0;
	std::size_t blockAlignment = 0;
	std::size_t blockCount = 0;
	FreeNode* 	freeListHead = nullptr;

public:
	FixedBlockPool(std::size_t blockSizeBytes, std::size_t blockAlignment, std::size_t blockCount)
	{
		std::size_t minimumBlockSize = sizeof(FreeNode);
		std::size_t adjustedBlockSize = blockSizeBytes;

		if (adjustedBlockSize < minimumBlockSize)
			adjustedBlockSize = minimumBlockSize;

		std::size_t remainder = adjustedBlockSize % blockAlignment;

		if (remainder != 0)
			adjustedBlockSize = adjustedBlockSize + (blockAlignment - remainder);

		this->blockSizeBytes = adjustedBlockSize;
		this->blockAlignment = blockAlignment;
		this->blockCount 	 = blockCount;

		std::size_t totalSizeBytes = this->blockSizeBytes * this->blockCount;

		this->poolMemory = ::operator new(totalSizeBytes, std::align_val_t(this->blockAlignment));

		std::byte* base = static_cast<std::byte*>(this->poolMemory);

		this->freeListHead = nullptr;

		std::size_t i = 0;

		while (i < this->blockCount)
		{
			std::byte* blockAddress = base + (i * this->blockSizeBytes);
			FreeNode* node = reinterpret_cast<FreeNode*>(blockAddress);
			node->next = this->freeListHead;
			this->freeListHead = node;
			i = i + 1;
		}
	}

	~FixedBlockPool()
	{
		this->Destroy();
	}

	void* Allocate()
	{
		if (this->freeListHead == nullptr)
		{
			return nullptr;
		}

		FreeNode* node = this->freeListHead;
		this->freeListHead = node->next;
		return node;
	}

	void Deallocate(void* ptr)
	{
		if (ptr == nullptr)
		{
			return;
		}

		if (!this->Owns(ptr))
		{
			throw std::invalid_argument("pointer does not belong to this pool");
		}

		FreeNode* node = static_cast<FreeNode*>(ptr);
		node->next = this->freeListHead;
		this->freeListHead = node;
	}

	bool Owns(void const* ptr) const
	{
		if (this->poolMemory == nullptr)
		{
			return false;
		}

		std::byte const* base = static_cast<std::byte const*>(this->poolMemory);
		std::byte const* end = base + (this->blockSizeBytes * this->blockCount);
		std::byte const* p = static_cast<std::byte const*>(ptr);

		if (p < base)
		{
			return false;
		}

		if (p >= end)
		{
			return false;
		}

		std::ptrdiff_t offset = 0;
		offset = p - base;

		if ((static_cast<std::size_t>(offset) % this->blockSizeBytes) != 0)
		{
			return false;
		}

		return true;
	}

	std::size_t GetBlockSizeBytes() const
	{
		return this->blockSizeBytes;
	}

	std::size_t GetBlockAlignment() const
	{
		return this->blockAlignment;
	}

	std::size_t GetBlockCount() const
	{
		return this->blockCount;
	}

private:

	void Destroy()
	{
		if (this->poolMemory != nullptr)
		{
			::operator delete(this->poolMemory, std::align_val_t(this->blockAlignment));
			this->poolMemory = nullptr;
		}

		this->blockSizeBytes = 0;
		this->blockAlignment = 0;
		this->blockCount = 0;
		this->freeListHead = nullptr;
	}
};

template <typename T>
class TypedFixedPool
{
	FixedBlockPool pool;
public:
	explicit TypedFixedPool(std::size_t count)
		: pool(sizeof(T), alignof(T), count) {}

	template <typename... Args>
	T* Create(Args&&... args)
	{
		void* memory = this->pool.Allocate();

		if (memory == nullptr)
		{
			return nullptr;
		}

		T* object = nullptr;
		object = ::new (memory) T(std::forward<Args>(args)...);
		return object;
	}

	void Destroy(T* object)
	{
		if (object == nullptr)
			return;

		object->~T();
		this->pool.Deallocate(object);
	}

	bool Owns(T const* object) const
	{
		return this->pool.Owns(object);
	}
};

struct Job
{
	int id;
	std::string name;

	Job(int id, std::string name)
		: id(id), name(std::move(name))
	{
	}
};

int main()
{
	TypedFixedPool<Job> jobPool(1024);

	Job* a = nullptr;
	a = jobPool.Create(1, "compile");

	Job* b = nullptr;
	b = jobPool.Create(2, "link");

	std::cout << a->id << " " << a->name << "\n";
	std::cout << b->id << " " << b->name << "\n";

	jobPool.Destroy(b);
	jobPool.Destroy(a);

	return 0;
}
